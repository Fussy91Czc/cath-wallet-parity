<?php
declare(strict_types=1);

const MAX_REQUEST = 1048576;
const MAX_RECORDING_CIPHERTEXT = 256048;
const MAX_MP3_CIPHERTEXT = 512048; // 512000 bytes + sealed-box overhead
const MAX_PAYMENT_CIPHERTEXT = 704048; // UTF-8 text + optional base64 audio, all sealed
const RETENTION = 30 * 86400;

function answer(int $code, array $value): never
{
    http_response_code($code);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    echo json_encode($value, JSON_THROW_ON_ERROR | JSON_UNESCAPED_SLASHES);
    exit;
}
function reject(int $code, string $error): never
{
    answer($code, ['ok' => false, 'error' => $error]);
}
function field(array $request, string $name, string $pattern): string
{
    $value = $request[$name] ?? null;
    if (!is_string($value) || preg_match($pattern, $value) !== 1) {
        reject(400, 'invalid_request');
    }
    return $value;
}
function address(array $request, string $name): string
{
    return field($request, $name, '/\AC[1-9A-HJ-NP-Za-km-z]{94}\z/');
}
function hex64(array $request, string $name): string
{
    return field($request, $name, '/\A[0-9a-f]{64}\z/');
}
function verifySpend(string $directory, string $address, string $signature, string $message): void
{
    $file = $directory . '/cath-verify-spend';
    $pipes = [];
    $proc = proc_open([$file], [0 => ['pipe', 'r'], 1 => ['file','/dev/null','w'],
                               2 => ['file','/dev/null','w']], $pipes);
    if (!is_resource($proc)) {
        reject(503, 'verification_unavailable');
    }
    $input = "$address\n$signature\n$message";
    $written = fwrite($pipes[0], $input);
    fclose($pipes[0]);
    $status = proc_close($proc);
    if ($status !== 0 || $written !== strlen($input)) {
        reject($status === 1 ? 403 : 503, 'signature_not_verified');
    }
}
function statement(PDO $db, string $sql, array $args = []): PDOStatement
{
    $stmt = $db->prepare($sql);
    $stmt->execute($args);
    return $stmt;
}
function table(PDO $db): void
{
    $db->exec('CREATE TABLE IF NOT EXISTS keys (address TEXT PRIMARY KEY, public_key TEXT NOT NULL, signature TEXT NOT NULL);
               CREATE TABLE IF NOT EXISTS clips (
                 recipient TEXT NOT NULL, id TEXT NOT NULL, sender TEXT NOT NULL,
                 format TEXT NOT NULL, proof TEXT NOT NULL, ciphertext BLOB NOT NULL,
                 added INTEGER NOT NULL, PRIMARY KEY(recipient, id)
               );
               CREATE INDEX IF NOT EXISTS clips_added ON clips(added);
               CREATE INDEX IF NOT EXISTS clips_sender ON clips(sender, added);
               CREATE TABLE IF NOT EXISTS counters (bucket TEXT PRIMARY KEY, expires INTEGER NOT NULL, n INTEGER NOT NULL);
               CREATE INDEX IF NOT EXISTS counters_expires ON counters(expires);');
}

try {
    if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
        header('Allow: POST');
        reject(405, 'post_required');
    }
    if (strtolower(trim(explode(';', $_SERVER['CONTENT_TYPE'] ?? '')[0])) !== 'application/json') {
        reject(415, 'json_required');
    }
    $length = (int) ($_SERVER['CONTENT_LENGTH'] ?? 0);
    if ($length < 2 || $length > MAX_REQUEST) reject(413, 'invalid_length');
    $raw = file_get_contents('php://input', false, null, 0, MAX_REQUEST + 1);
    if ($raw === false || strlen($raw) !== $length) reject(400, 'invalid_length');
    try {
        $request = json_decode($raw, true, 8, JSON_THROW_ON_ERROR);
    } catch (JsonException) {
        reject(400, 'invalid_json');
    }
    if (!is_array($request)) reject(400, 'invalid_json');
    $action = $request['action'] ?? null;
    if (!in_array($action, ['health','register','key','index','inbox','upload'], true)) {
        reject(400, 'invalid_action');
    }

    $directory = '/var/lib/sentinelx/cath-payment-voice';
    if (PHP_SAPI === 'cli-server' && getenv('CATH_VOICE_TEST_PATH') !== false) {
        $directory = getenv('CATH_VOICE_TEST_PATH');
    }
    if (!is_dir($directory) || !is_executable($directory . '/cath-verify-spend')) {
        reject(503, 'service_unavailable');
    }
    umask(0077);
    $db = new PDO('sqlite:' . $directory . '/db/voice.sqlite', null, null, [PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION]);
    $db->exec('PRAGMA busy_timeout=2500; PRAGMA max_page_count=65536;');
    table($db);
    if ($action === 'health') answer(200, ['ok' => true, 'version' => 2,
        'formats' => ['ogg', 'm4a', 'mp3', 'payment-v1']]);

    $now = time();
    $ip = $_SERVER['REMOTE_ADDR'] ?? 'unknown';
    $window = intdiv($now, 600);
    $bucket = hash('sha256', $ip . '|' . $window);
    $db->exec('BEGIN IMMEDIATE');
    statement($db, 'DELETE FROM counters WHERE expires < ?', [$now]);
    statement($db, 'INSERT INTO counters VALUES (?, ?, 1) ON CONFLICT(bucket) DO UPDATE SET n=n+1',
        [$bucket, ($window + 1)*600]);
    $requests = (int) statement($db, 'SELECT n FROM counters WHERE bucket=?', [$bucket])->fetchColumn();
    $db->exec('COMMIT');
    if ($requests > 120) reject(429, 'rate_limit');

    if ($action === 'key') {
        $receiver = address($request, 'address');
        $result = statement($db, 'SELECT public_key AS key, signature FROM keys WHERE address=?', [$receiver])->fetch(PDO::FETCH_ASSOC);
        if ($result === false) reject(404, 'receiver_unregistered');
        answer(200, ['ok' => true, 'formats' => ['ogg', 'm4a', 'mp3', 'payment-v1']] + $result);
    }

    $signature = field($request, 'signature', '/\ASigV2[1-9A-HJ-NP-Za-km-z]{88}\z/');
    if ($action === 'register') {
        $receiver = address($request, 'address');
        $key = hex64($request, 'key');
        verifySpend($directory, $receiver, $signature, "CATH-VOICE-REGISTER-1\n$receiver\n$key");
        $db->exec('BEGIN IMMEDIATE');
        $existing = statement($db, 'SELECT public_key FROM keys WHERE address=?', [$receiver])->fetchColumn();
        if ($existing !== false && !hash_equals($existing, $key)) {
            $db->exec('ROLLBACK');
            reject(409, 'key_already_registered');
        }
        statement($db, 'INSERT OR IGNORE INTO keys VALUES (?, ?, ?)', [$receiver, $key, $signature]);
        $db->exec('COMMIT');
        answer(200, ['ok' => true]);
    }
    if ($action === 'index') {
        $receiver = address($request, 'address');
        $stamp = field($request, 'timestamp', '/\A[1-9][0-9]{9}\z/');
        $nonce = field($request, 'nonce', '/\A[0-9a-f]{32}\z/');
        if (abs($now - (int) $stamp) > 180) reject(403, 'expired_request');
        verifySpend($directory, $receiver, $signature, "CATH-VOICE-INDEX-1\n$receiver\n$stamp\n$nonce");
        $ids = statement($db, 'SELECT id FROM clips WHERE recipient=? AND added>? ORDER BY added DESC,id LIMIT 2000',
            [$receiver,$now-RETENTION])->fetchAll(PDO::FETCH_COLUMN);
        answer(200, ['ok' => true, 'ids' => $ids]);
    }
    $id = hex64($request, 'id');
    if ($action === 'inbox') {
        $receiver = address($request, 'address');
        $stamp = field($request, 'timestamp', '/\A[1-9][0-9]{9}\z/');
        $nonce = field($request, 'nonce', '/\A[0-9a-f]{32}\z/');
        if (abs($now - (int) $stamp) > 180) reject(403, 'expired_request');
        verifySpend($directory, $receiver, $signature, "CATH-VOICE-INBOX-1\n$receiver\n$id\n$stamp\n$nonce");
        $result = statement($db, 'SELECT format, proof, ciphertext FROM clips WHERE recipient=? AND id=? AND added>?',
            [$receiver, $id, $now - RETENTION])->fetch(PDO::FETCH_ASSOC);
        if ($result === false) reject(404, 'clip_unavailable');
        $result['ciphertext'] = base64_encode($result['ciphertext']);
        answer(200, ['ok' => true] + $result);
    }

    $sender = address($request, 'from');
    $receiver = address($request, 'to');
    $key = hex64($request, 'key');
    $format = field($request, 'format', '/\A(?:ogg|m4a|mp3|payment-v1)\z/');
    $proof = field($request, 'proof', '/\AOutProofV2[1-9A-HJ-NP-Za-km-z]{100,2360}\z/');
    $encoded = $request['ciphertext'] ?? null;
    if (!is_string($encoded) || strlen($encoded) > 938732) reject(400, 'invalid_clip');
    $clip = base64_decode($encoded, true);
    $minimum = $format === 'payment-v1' ? 50 : 176;
    $maximum = match ($format) {
        'payment-v1' => MAX_PAYMENT_CIPHERTEXT,
        'mp3' => MAX_MP3_CIPHERTEXT,
        default => MAX_RECORDING_CIPHERTEXT,
    };
    if ($clip === false || strlen($clip) <= $minimum || strlen($clip) > $maximum ||
        base64_encode($clip) !== $encoded) reject(400, 'invalid_clip');
    $digest = hash('sha256', $clip);
    verifySpend($directory, $sender, $signature, "CATH-VOICE-UPLOAD-1\n$sender\n$receiver\n$id\n$digest\n$key\n$format\n$proof");

    $db->exec('BEGIN IMMEDIATE');
    statement($db, 'DELETE FROM clips WHERE added<=?', [$now - RETENTION]);
    $current = statement($db, 'SELECT public_key FROM keys WHERE address=?', [$receiver])->fetchColumn();
    if ($current === false || !hash_equals($current, $key)) {
        $db->exec('ROLLBACK');
        reject(409, 'receiver_key_changed');
    }
    $old = statement($db, 'SELECT sender, format, ciphertext FROM clips WHERE recipient=? AND id=?',
        [$receiver, $id])->fetch(PDO::FETCH_ASSOC);
    if ($old !== false) {
        $db->exec('ROLLBACK');
        if (hash_equals($old['sender'], $sender) && $old['format'] === $format && hash_equals($old['ciphertext'], $clip)) {
            answer(200, ['ok' => true]);
        }
        reject(409, 'clip_conflict');
    }
    $sent = (int) statement($db, 'SELECT count(*) FROM clips WHERE sender=? AND added>?',
        [$sender, $now - 86400])->fetchColumn();
    if ($sent >= 24) {
        $db->exec('ROLLBACK');
        reject(429, 'sender_daily_limit');
    }

    $stmt = $db->prepare('INSERT INTO clips VALUES (?, ?, ?, ?, ?, ?, ?)');
    foreach ([$receiver, $id, $sender, $format, $proof] as $index => $value) {
        $stmt->bindValue($index + 1, $value, PDO::PARAM_STR);
    }
    $stmt->bindValue(6, $clip, PDO::PARAM_LOB);
    $stmt->bindValue(7, $now, PDO::PARAM_INT);
    $stmt->execute();
    $db->exec('COMMIT');
    answer(200, ['ok' => true]);
} catch (Throwable $failure) {
    error_log('CATH voice service failure: ' . get_class($failure));
    reject(503, 'service_unavailable');
}
