
#include <string>
#include <cstring>
#include "cryptonote_basic/cryptonote_basic_impl.h"
#include "cryptonote_basic/cryptonote_basic.h"
std::string nativeFixture(bool testnet) {
    cryptonote::account_public_address synthetic{};
    static const unsigned char pub[32]={0x58,0x66,0x66,0x66,0x66,0x66,0x66,0x66,
        0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,
        0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66};
    static_assert(sizeof(synthetic.m_spend_public_key)==32);
    std::memcpy(&synthetic.m_spend_public_key,pub,32); std::memcpy(&synthetic.m_view_public_key,pub,32);
    return cryptonote::get_account_address_as_str(testnet?cryptonote::TESTNET:cryptonote::MAINNET,false,synthetic);
}
bool nativeValidate(const std::string& value) {
    cryptonote::address_parse_info info{};
    return cryptonote::get_account_address_from_str(info,cryptonote::MAINNET,value);
}

