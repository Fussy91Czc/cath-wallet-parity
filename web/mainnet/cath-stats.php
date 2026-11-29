<?php
declare(strict_types=1);

header('Content-Type: application/json; charset=utf-8');
header('X-Content-Type-Options: nosniff');
header('Access-Control-Allow-Origin: *');
header('Cache-Control: public, max-age=30, s-maxage=30');

function reply(array $data, int $status = 200): never
{
    http_response_code($status);
    if ($status >= 400) header('Cache-Control: no-store');
    echo json_encode($data, JSON_THROW_ON_ERROR | JSON_UNESCAPED_SLASHES);
    exit;
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'GET') {
    header('Allow: GET');
    reply(['error' => 'method_not_allowed'], 405);
}

require_once __DIR__ . '/network.php';
[$profile, $genesis] = cathNetwork();
$ports = ['sha256d' => 43433, 'scrypt' => 43434, 'randomx' => 43435];
$requested = $_GET['algo'] ?? null;
if ($requested !== null && (!is_string($requested) || !isset($ports[$requested]))) {
    reply(['error' => 'unknown_algorithm', 'supported' => array_keys($ports)], 400);
}

function readSnapshot(string $path, int $limit): array
{
    if (!is_file($path)) return [];
    $data = @file_get_contents($path, false, null, 0, $limit + 1);
    if (!is_string($data) || strlen($data) > $limit) return [];
    $parsed = json_decode($data, true, 24);
    return is_array($parsed) ? $parsed : [];
}

function optionalNumber(mixed $value): int|float|null
{
    return (is_int($value) || is_float($value)) && is_finite((float)$value) && $value >= 0 ? $value : null;
}

$now = time();
$pool = readSnapshot(__DIR__ . '/pool-data/status.json', 250000);
$poolTime = $pool['observed_until'] ?? null;
$poolFresh = ($pool['network'] ?? '') === $profile && ($pool['genesis'] ?? '') === $genesis &&
    ($pool['ready'] ?? false) === true && is_int($poolTime) && $poolTime <= $now + 10 && $now - $poolTime <= 120;
$networkPath = sys_get_temp_dir() . '/lajkto-cath-graph-v1/network.json';
$network = readSnapshot($networkPath, 850000);
$networkTime = $network['observed'] ?? null;
$networkFresh = ($network['genesis'] ?? '') === $genesis && is_int($networkTime) &&
    $networkTime <= $now + 10 && $now - $networkTime <= 120 && isset($network['current'], $network['height']);

if (!$networkFresh && function_exists('curl_init')) {
    // The chart endpoint owns the replay cache, including validation of the CATH genesis.
    // The public API returns a partial response if the telemetry service is unavailable.
    $refresh = curl_init('https://lajkto.eu/cath/mainnet/cath-network.php');
    curl_setopt_array($refresh, [
        CURLOPT_RETURNTRANSFER => true,
        CURLOPT_FOLLOWLOCATION => false,
        CURLOPT_CONNECTTIMEOUT_MS => 700,
        CURLOPT_TIMEOUT_MS => 2200,
        CURLOPT_HTTPHEADER => ['Accept: application/json'],
    ]);
    curl_exec($refresh);
    $network = readSnapshot($networkPath, 850000);
    $networkTime = $network['observed'] ?? null;
    $networkFresh = ($network['genesis'] ?? '') === $genesis && is_int($networkTime) &&
        $networkTime <= time() + 10 && time() - $networkTime <= 120 && isset($network['current'], $network['height']);
}

$result = [
    'coin' => 'CATH',
    'profile' => $profile,
    'genesis' => $genesis,
    'network' => [
        'status' => $networkFresh ? 'live' : 'unavailable',
        'height' => $networkFresh ? $network['height'] : null,
        'block_time' => $networkFresh ? $network['end'] : null,
        'observed_at' => $networkFresh ? gmdate('c', $networkTime) : null,
        'hashrate_window_seconds' => 900,
        'hashrate_status' => 'unavailable',
        'confirmed_work_method' => 'confirmed_work_divided_by_complete_round_time',
    ],
    'pool' => [
        'status' => $poolFresh ? 'live' : 'unavailable',
        'observed_at' => $poolFresh ? gmdate('c', $poolTime) : null,
        'min_payout' => 20,
        'modes' => ['shared' => ['login_password' => 'x', 'fee_percent' => 1],
                     'solo' => ['login_password' => 'solo', 'fee_percent' => 2]],
    ],
    'algorithms' => [],
];

foreach (array_keys($ports) as $index => $algorithm) {
    if ($requested !== null && $requested !== $algorithm) continue;
    $stats = $poolFresh ? ($pool['algorithms'][$algorithm] ?? []) : [];
    $result['algorithms'][$algorithm] = [
        'difficulty' => $networkFresh ? optionalNumber($network['next_difficulty'][$index] ?? $network['current'][1][$index] ?? null) : null,
        'target' => $networkFresh && preg_match('/^[a-f0-9]{64}$/D', $network['next_targets'][$index] ?? '')
            ? $network['next_targets'][$index] : null,
        'network_hashrate' => null,
        'confirmed_work_per_second' => $networkFresh ? optionalNumber($network['current'][2][$index] ?? null) : null,
        'pool_hashrate' => optionalNumber($stats['hashrate'] ?? null),
        'pool_miners' => optionalNumber($stats['miners'] ?? null),
        'pool_blocks' => optionalNumber($stats['blocks'] ?? null),
        'stratum' => 'stratum+tcp://46.36.37.246:' . $ports[$algorithm],
    ];
}

reply($result, $poolFresh || $networkFresh ? 200 : 503);
