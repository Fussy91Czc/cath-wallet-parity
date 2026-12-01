/* CATH pay-to-address service message verifier. See LICENSE-UPSTREAM.txt. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sodium.h>
#include "crypto-ops.h"
#include "keccak.h"

static int base58(const char *text, uint8_t *dest, size_t bytes)
{
    const char symbols[] = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
    const size_t encoded[] = {0, 2, 3, 5, 6, 7, 9, 10, 11};
    if (strlen(text) != bytes / 8 * 11 + encoded[bytes % 8])
        return 0;
    for (size_t left = bytes; left != 0;) {
        size_t count = left > 8 ? 8 : left;
        uint64_t value = 0;
        for (size_t j = 0; j < encoded[count]; ++j) {
            const char *found = strchr(symbols, *text++);
            if (!found || (size_t)(found - symbols) >= 58)
                return 0;
            uint64_t digit = (uint64_t)(found - symbols);
            if (value > (UINT64_MAX - digit) / 58)
                return 0;
            value = value * 58 + digit;
        }
        if (count < 8 && (value >> (8 * count)) != 0)
            return 0;
        for (size_t j = count; j > 0; --j) {
            dest[j - 1] = (uint8_t)value;
            value >>= 8;
        }
        dest += count;
        left -= count;
    }
    return 1;
}

static int line(char *buffer, size_t left)
{
    if (!fgets(buffer, (int)left, stdin))
        return 0;
    size_t size = strlen(buffer);
    if (size == 0 || buffer[size - 1] != '\n')
        return 0;
    buffer[size - 1] = '\0';
    return 1;
}

static int verify(const uint8_t public_keys[64], const uint8_t sig[64], const uint8_t *text, size_t length)
{
    static const char domain[] = "MoneroMessageSignature";
    const uint8_t mode = 0;
    uint8_t varint[10], transcript[96], expected[32], difference[32];
    size_t n = 0;
    for (size_t left = length;; left >>= 7) {
        varint[n++] = (uint8_t)((left & 0x7f) | (left >= 128 ? 0x80 : 0));
        if (left < 128) break;
    }
    if (!crypto_core_ed25519_is_valid_point(public_keys) ||
        !crypto_core_ed25519_is_valid_point(public_keys + 32) ||
        sc_check(sig) || sc_check(sig + 32) || !sc_isnonzero(sig))
        return 0;

    KECCAK_CTX ctx;
    keccak_init(&ctx);
    keccak_update(&ctx,(const uint8_t*)domain,sizeof(domain));
    keccak_update(&ctx,public_keys,64);
    keccak_update(&ctx,&mode,1);
    keccak_update(&ctx,varint,n);
    keccak_update(&ctx,text,length);
    keccak_finish(&ctx,transcript);
    memcpy(transcript + 32,public_keys,32);

    ge_p3 key;
    ge_p2 commitment;
    if (ge_frombytes_vartime(&key,public_keys) != 0)
        return 0;
    ge_double_scalarmult_base_vartime(&commitment,sig,&key,sig + 32);
    ge_tobytes(transcript + 64,&commitment);
    static const uint8_t identity[32] = {1};
    if (memcmp(transcript + 64,identity,32) == 0)
        return 0;
    keccak(transcript,sizeof(transcript),expected,sizeof(expected));
    sc_reduce32(expected);
    sc_sub(difference,expected,sig);
    return sc_isnonzero(difference) == 0;
}

int main(void)
{
    char address[100], signature[100];
    uint8_t info[69], sig[64], message[4097], checksum[32];
    if (sodium_init() < 0 || !line(address,sizeof(address)) ||
        !line(signature,sizeof(signature)) || strncmp(signature,"SigV2",5) != 0)
        return 1;
    const size_t length=fread(message,1,sizeof(message),stdin);
    if (ferror(stdin) || length == 0 || length >= sizeof(message) ||
        !base58(address,info,sizeof(info)) || info[0] != 66 ||
        !base58(signature + 5,sig,sizeof(sig)))
        return 1;
    keccak(info,65,checksum,sizeof(checksum));
    return memcmp(info + 65,checksum,4) == 0 && verify(info + 1,sig,message,length) ? 0 : 1;
}
