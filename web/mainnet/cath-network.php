<?php
declare(strict_types=1);

header('Content-Type: application/json; charset=utf-8');
header('Cache-Control: no-store');
header('X-Content-Type-Options: nosniff');

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'GET') {
    header('Allow: GET');
    http_response_code(405);
    echo '{"error":"GET required"}';
    return;
}

require_once __DIR__ . '/network.php';
$directory = sys_get_temp_dir() . '/lajkto-cath-graph-v1';
$feed = $directory . '/network.json';
try {
    $updated = is_file($feed) ? filemtime($feed) : false;
    if ($updated === false || time() - $updated >= 30) {
        if (!function_exists('proc_open')) {
            throw new RuntimeException('CATH telemetry runtime unavailable');
        }
        $status = [];
        $process = proc_open(
            ['/usr/bin/python3', dirname(__DIR__, 2) . '/pool/assets/cath-network.py', (string)cathNodePort('a'), $directory],
            [0 => ['file', '/dev/null', 'r'], 1 => ['file', '/dev/null', 'w'], 2 => ['file', '/dev/null', 'w']],
            $status
        );
        if (is_resource($process)) {
            $deadline = microtime(true) + 9;
            do {
                $running = proc_get_status($process)['running'];
                if ($running) usleep(25000);
            } while ($running && microtime(true) < $deadline);
            if ($running) proc_terminate($process);
            proc_close($process);
        }
    }
    $data = is_file($feed) ? file_get_contents($feed, false, null, 0, 850001) : false;
    if ($data === false || strlen($data) > 850000) {
        throw new RuntimeException('CATH network data unavailable');
    }
    $checked = json_decode($data, true, 48, JSON_THROW_ON_ERROR);
    if (($checked['genesis'] ?? '') !== cathNetwork()[1] ||
        !is_int($checked['observed'] ?? null) || time() - $checked['observed'] > 120) {
        throw new RuntimeException('CATH network data expired');
    }
    echo $data;
} catch (Throwable $error) {
    http_response_code(503);
    echo '{"error":"CATH network metrics unavailable"}';
}
