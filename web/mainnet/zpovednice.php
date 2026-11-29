<?php
declare(strict_types=1);

header('Content-Type: application/json; charset=utf-8');
header('X-Content-Type-Options: nosniff');
header('Cache-Control: no-store');

const ROOMS = ['global'=>'Global', 'cz'=>'Čeština', 'sk'=>'Slovenčina', 'en'=>'English',
               'de'=>'Deutsch', 'fr'=>'Français', 'pl'=>'Polski', 'es'=>'Español',
               'it'=>'Italiano', 'pt'=>'Português', 'nl'=>'Nederlands'];
const SESSION_TTL = 3600;
const MESSAGE_TTL = 86400;

function output(array $body, int $code = 200): never
{
    http_response_code($code);
    echo json_encode($body, JSON_THROW_ON_ERROR | JSON_UNESCAPED_UNICODE);
    exit;
}

function fail(string $reason, int $code): never
{
    output(['ok'=>false, 'error'=>$reason], $code);
}

function sql(PDO $db, string $query, array $args = []): PDOStatement
{
    $statement = $db->prepare($query);
    $statement->execute($args);
    return $statement;
}

function nickname(string $room): string
{
    $names = match ($room) {
        'cz', 'sk' => ['Opat BezSignálu', 'Sestra Svatý Ping', 'Kardinál Tří Hashů',
            'Bratr Půlnoční Reboot', 'Páter Poslední Podíl', 'Jáhen Wi-Fi', 'Kacíř s Účtenkou',
            'Biskup Bez Kabelu', 'Mnich v Režimu Letadlo', 'Svatý Reset z Modemu'],
        'de' => ['Abt Ohne Signal', 'Schwester Sancta Ping', 'Kardinal Drei Hashes',
            'Bruder Mitternachtsreset', 'Bischof Ohne Kabel', 'Diakon WLAN'],
        default => ['Abbot No Signal', 'Sister Holy Ping', 'Cardinal Three Hashes',
            'Brother Midnight Reboot', 'Bishop No Cable', 'Deacon Wi-Fi', 'Saint Router Reset',
            'Friar Out of Office', 'Sister Packet Loss', 'The Barefoot Byte'],
    };
    return $names[random_int(0, count($names) - 1)] . ' ' . random_int(100, 999);
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
    header('Allow: POST');
    fail('method_not_allowed', 405);
}
$raw = file_get_contents('php://input', false, null, 0, 8193);
$args = is_string($raw) && strlen($raw) <= 8192 ? json_decode($raw, true, 8) : null;
$action = $args['action'] ?? null;
if (!is_string($action) || !in_array($action, ['rooms','join','leave','poll','send','report'], true)) {
    fail('invalid_request', 400);
}
if ($action === 'rooms') output(['ok'=>true, 'rooms'=>ROOMS]);

$dir = sys_get_temp_dir() . '/lajkto-cath-zpovednice-v1';
if ((!is_dir($dir) && !@mkdir($dir, 0700) && !is_dir($dir)) ||
    is_link($dir) || (fileperms($dir) & 0077) !== 0) {
    fail('storage_unavailable', 503);
}

try {
    umask(0077);
    $db = new PDO('sqlite:' . $dir . '/chat.sqlite', null, null, [
        PDO::ATTR_ERRMODE=>PDO::ERRMODE_EXCEPTION, PDO::ATTR_DEFAULT_FETCH_MODE=>PDO::FETCH_ASSOC,
    ]);
    $db->exec("PRAGMA busy_timeout = 2500;
        CREATE TABLE IF NOT EXISTS private_config (id INTEGER PRIMARY KEY CHECK(id=1), salt TEXT NOT NULL);
        CREATE TABLE IF NOT EXISTS sessions (
            token TEXT PRIMARY KEY, visitor TEXT NOT NULL, nick TEXT NOT NULL,
            room TEXT NOT NULL, created INTEGER NOT NULL, seen INTEGER NOT NULL,
            last_post INTEGER NOT NULL DEFAULT 0, last_body TEXT NOT NULL DEFAULT ''
        );
        CREATE INDEX IF NOT EXISTS chat_visitors ON sessions(visitor, created);
        CREATE INDEX IF NOT EXISTS chat_presence ON sessions(room, seen);
        CREATE TABLE IF NOT EXISTS messages (
            id INTEGER PRIMARY KEY AUTOINCREMENT, room TEXT NOT NULL, actor TEXT NOT NULL,
            nick TEXT NOT NULL, body TEXT NOT NULL, created INTEGER NOT NULL
        );
        CREATE INDEX IF NOT EXISTS chat_messages ON messages(room, id);
        CREATE TABLE IF NOT EXISTS reports (
            msg INTEGER NOT NULL, reporter TEXT NOT NULL, created INTEGER NOT NULL,
            PRIMARY KEY(msg, reporter)
        )");

    $now = time();
    $token = $args['token'] ?? '';
    $token = is_string($token) && preg_match('/^[a-f0-9]{64}$/D', $token) ? $token : '';
    $actor = $token !== '' ? hash('sha256', $token) : '';
    $session = $actor === '' ? false :
        sql($db, 'SELECT * FROM sessions WHERE token=? AND created>?', [$actor, $now - SESSION_TTL])->fetch();

    if ($action === 'join') {
        $room = $args['room'] ?? '';
        if (!is_string($room) || !isset(ROOMS[$room])) fail('invalid_room', 400);
        $db->exec('BEGIN IMMEDIATE');
        sql($db, 'DELETE FROM sessions WHERE created<=?', [$now - SESSION_TTL]);
        sql($db, 'DELETE FROM messages WHERE created<=?', [$now - MESSAGE_TTL]);
        sql($db, 'DELETE FROM reports WHERE created<=?', [$now - MESSAGE_TTL]);
        if (!$session) {
            sql($db, 'INSERT OR IGNORE INTO private_config VALUES(1,?)', [bin2hex(random_bytes(32))]);
            $salt = $db->query('SELECT salt FROM private_config WHERE id=1')->fetchColumn();
            $visitor = hash_hmac('sha256', (string)($_SERVER['REMOTE_ADDR'] ?? 'local'), (string)$salt);
            if ((int)sql($db, 'SELECT COUNT(*) FROM sessions WHERE visitor=? AND created>=?',
                [$visitor, $now - 60])->fetchColumn() >= 6) {
                $db->exec('ROLLBACK');
                fail('rate_limited', 429);
            }
            $token = bin2hex(random_bytes(32));
            $actor = hash('sha256', $token);
            $session = ['nick'=>nickname($room), 'created'=>$now];
            sql($db, 'INSERT INTO sessions(token,visitor,nick,room,created,seen) VALUES(?,?,?,?,?,?)',
                [$actor, $visitor, $session['nick'], $room, $now, $now]);
        } else {
            sql($db, 'UPDATE sessions SET room=?,seen=? WHERE token=?', [$room, $now, $actor]);
        }
        $db->exec('COMMIT');
        output(['ok'=>true, 'token'=>$token, 'nick'=>$session['nick'], 'room'=>$room,
                'expires_at'=>(int)$session['created'] + SESSION_TTL]);
    }

    if (!$session) fail('session_expired', 401);
    $room = $session['room'];
    if ($action === 'leave') {
        sql($db, "UPDATE sessions SET room='',seen=0 WHERE token=?", [$actor]);
        output(['ok'=>true]);
    }
    if (!isset(ROOMS[$room])) fail('not_in_room', 409);

    if ($action === 'poll') {
        if ($now - $session['seen'] >= 15)
            sql($db, 'UPDATE sessions SET seen=? WHERE token=?', [$now, $actor]);
        $after = $args['after'] ?? 0;
        if (!is_int($after) || $after < 0) fail('invalid_request', 400);
        $messages = sql($db, 'SELECT id,nick,body,created,actor=? AS mine FROM (
            SELECT id,nick,body,created,actor FROM messages WHERE room=? AND id>? AND created>?
            ORDER BY id DESC LIMIT 60) ORDER BY id', [$actor, $room, $after, $now - MESSAGE_TTL])->fetchAll();
        $online = (int)sql($db, 'SELECT COUNT(*) FROM sessions WHERE room=? AND seen>=? AND created>?',
            [$room, $now - 120, $now - SESSION_TTL])->fetchColumn();
        output(['ok'=>true, 'messages'=>$messages, 'online'=>$online]);
    }

    if ($action === 'send') {
        $body = $args['text'] ?? '';
        if (!is_string($body) || !mb_check_encoding($body, 'UTF-8')) fail('invalid_request', 400);
        $body = trim(preg_replace('/[\p{Cc}\p{Cf}]+/u', ' ', $body));
        if ($body === '' || mb_strlen($body) > 500) fail('invalid_length', 400);
        if (preg_match('~https?://|www\.|(?:\d[\p{Zs}().+-]*){8,}~iu', $body))
            fail('links_or_phone', 422);
        $textHash = hash('sha256', mb_strtolower($body));
        $db->exec('BEGIN IMMEDIATE');
        $written = sql($db, 'UPDATE sessions SET last_post=?,last_body=?,seen=?
            WHERE token=? AND room=? AND created>? AND last_post<=?
            AND (last_body<>? OR last_post<=?)',
            [$now, $textHash, $now, $actor, $room, $now - SESSION_TTL, $now - 2, $textHash, $now - 60])->rowCount();
        if ($written !== 1) {
            $db->exec('ROLLBACK');
            fail('rate_limited', 429);
        }
        sql($db, 'INSERT INTO messages(room,actor,nick,body,created) VALUES(?,?,?,?,?)',
            [$room, $actor, $session['nick'], $body, $now]);
        sql($db, 'DELETE FROM messages WHERE room=? AND id < (
            SELECT id FROM messages WHERE room=? ORDER BY id DESC LIMIT 1 OFFSET 299)', [$room, $room]);
        $db->exec('COMMIT');
        output(['ok'=>true]);
    }

    $id = $args['id'] ?? null;
    if (!is_int($id) || $id < 1) fail('invalid_request', 400);
    $sender = sql($db, 'SELECT actor FROM messages WHERE room=? AND id=?', [$room, $id])->fetchColumn();
    if ($sender === false || hash_equals($sender, $actor)) fail('invalid_message', 400);
    sql($db, 'INSERT OR IGNORE INTO reports VALUES(?,?,?)', [$id, $session['visitor'], $now]);
    output(['ok'=>true]);
} catch (Throwable $error) {
    fail('storage_unavailable', 503);
}
