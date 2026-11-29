<?php
declare(strict_types=1);

function cathNetwork(): array
{
    $profiles = [
        'rehearsal' => ['cath-htp-rehearsal', 'ebb630104c61b8b0c80302d9f2ce6721819d89ec5e46608e3d62b3fd03cd8cc5', null, null],
        'rehearsal-10000' => ['cath-htp-rehearsal-10000', 'a657b1076ae155f1594fe908dba333b04a21f4b57fbbc932842a2cf9acee61b5', 10000, 1],
        'mainnet' => ['cath-htp-mainnet', '699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb', 10000, 1],
    ];
    $name = getenv('CATH_NETWORK');
    if (!is_string($name) || !isset($profiles[$name])) {
        throw new RuntimeException('Set the CATH network for this endpoint');
    }
    return $profiles[$name];
}

function cathNodePort(string $node): int
{
    if ($node !== 'a' && $node !== 'b') {
        throw new InvalidArgumentException('Unknown CATH replica');
    }
    $value = getenv('CATH_NODE_' . strtoupper($node) . '_PORT');
    if (!is_string($value) || !ctype_digit($value) || (int)$value < 1 || (int)$value > 65535) {
        throw new RuntimeException('CATH replica is unavailable');
    }
    return (int)$value;
}
