<?php
declare(strict_types=1);

require_once __DIR__ . '/network.php';

function cathNativeRead(string $node, string $method, array $params = []): array
{
    $body = json_encode(['jsonrpc' => '2.0', 'id' => 1, 'method' => $method, 'params' => (object)$params], JSON_THROW_ON_ERROR);
    $context = stream_context_create(['http' => ['method' => 'POST', 'header' => "Content-Type: application/json\r\nConnection: close\r\n",
        'content' => $body, 'follow_location' => 0, 'timeout' => 8, 'ignore_errors' => false]]);
    $data = @file_get_contents('http://127.0.0.1:' . cathNodePort($node) . '/json_rpc', false, $context, 0, 72 * 1024 * 1024 + 1);
    if ($data === false || strlen($data) > 72 * 1024 * 1024) {
        throw new RuntimeException('Peer unavailable');
    }
    $rpc = json_decode($data, true, 48, JSON_THROW_ON_ERROR);
    if (($rpc['result']['status'] ?? null) !== 'OK') {
        throw new OutOfBoundsException('Block or round unavailable');
    }
    return $rpc['result'];
}

function cathVerifyReplica(string $node): void
{
    [, $genesis, $stakingHeight, $rules] = cathNetwork();
    $header = cathNativeRead($node, 'get_block_header_by_height', ['height' => 0]);
    $info = cathNativeRead($node, 'get_info');
    if (($header['block_header']['hash'] ?? '') !== $genesis || ($info['nettype'] ?? '') !== 'mainnet' ||
        ($stakingHeight !== null && ($info['cath_staking_activation_height'] ?? null) !== $stakingHeight) ||
        ($rules !== null && ($info['cath_rules_version'] ?? null) !== $rules)) {
        throw new RuntimeException('Unexpected CATH network');
    }
}

function cathNativeHeader(array $header): array
{
    return array_intersect_key($header, array_flip(['height','hash','prev_hash','timestamp','wide_cumulative_difficulty',
        'wide_difficulty','reward','num_txes','htp_algorithm','block_size']));
}

function cathNativeQuery(string $node, string $action, array $args): array
{
    cathVerifyReplica($node);
    if ($action === 'tip') {
        return cathNativeHeader(cathNativeRead($node, 'get_last_block_header')['block_header']);
    }
    if ($action === 'hash') {
        $id = $args['hash'] ?? null;
        if (!is_string($id) || !preg_match('/^[0-9a-f]{64}$/D', $id)) {
            throw new InvalidArgumentException('Invalid block ID');
        }
        $h = cathNativeRead($node, 'get_block_header_by_hash', ['hash' => $id])['block_header'];
        if ($h['orphan_status'] ?? false) {
            throw new OutOfBoundsException('Block is outside the active chain');
        }
        return cathNativeHeader($h);
    }
    $start = $args['height'] ?? null;
    if (!is_string($start) || !preg_match('/^(0|[1-9][0-9]{0,14})$/D', $start)) {
        throw new InvalidArgumentException('Invalid height');
    }
    $height = (int)$start;
    if ($action === 'header') {
        return cathNativeHeader(cathNativeRead($node, 'get_block_header_by_height', ['height' => $height])['block_header']);
    }
    if ($action === 'headers') {
        $tip = cathNativeRead($node, 'get_last_block_header')['block_header']['height'];
        if ($height > $tip) {
            throw new OutOfBoundsException('Height exceeds tip');
        }
        return array_map('cathNativeHeader', cathNativeRead($node, 'get_block_headers_range',
            ['start_height' => $height, 'end_height' => min($height + 59, $tip)])['headers']);
    }
    $parent = $args['parent'] ?? null;
    if ($action !== 'round' || $height === 0 || !is_string($parent) || !preg_match('/^[0-9a-f]{64}$/D', $parent)) {
        throw new InvalidArgumentException('Invalid round request');
    }
    $round = cathNativeRead($node, 'get_cath_round', ['start_height' => $height, 'previous_block' => $parent]);
    return ['next_height' => $round['next_height'], 'last_block' => $round['last_block'],
        'blocks' => $round['blocks'] ?? [], 'transactions' => $round['transactions'] ?? []];
}

if (realpath($_SERVER['SCRIPT_FILENAME'] ?? '') === __FILE__) {
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    try {
        if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'GET') {
            header('Allow: GET');
            http_response_code(405);
            echo '{"error":"GET required"}';
            return;
        }
        $node = $_GET['node'] ?? 'a';
        $action = $_GET['action'] ?? 'tip';
        if (!is_string($node) || !is_string($action) ||
            !in_array($action, ['tip','header','hash','headers','round'], true)) {
            throw new InvalidArgumentException('Unknown peer request');
        }
        $result = cathNativeQuery($node, $action, $_GET);
        [$network, $genesis, $stakingHeight, $rules] = cathNetwork();
        echo json_encode(['network' => $network, 'genesis' => $genesis,
            'staking_activation_height' => $stakingHeight, 'cath_rules_version' => $rules,
            'node' => $node, 'result' => $result], JSON_THROW_ON_ERROR);
    } catch (InvalidArgumentException $error) {
        http_response_code(400); echo '{"error":"Invalid peer request"}';
    } catch (OutOfBoundsException $error) {
        http_response_code(404); echo '{"error":"Block or round unavailable"}';
    } catch (Throwable $error) {
        http_response_code(503); echo '{"error":"CATH peer unavailable"}';
    }
}
