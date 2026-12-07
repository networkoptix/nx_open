// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "utils.h"

#include <QCryptographicHash>

#include <openssl/core_names.h>
#include <openssl/evp.h>

#include <nx/utils/std/cppnx.h>

namespace nx::utils::auth {

namespace {

/** @return Empty buffer on failure. */
Buffer hmac(const char* digestName,
    std::string_view key,
    const std::vector<std::string_view>& messageParts)
{
    // Fetching an algorithm is relatively expensive in OpenSSL 3, so it is done only once.
    static const auto mac =
        nx::wrapUnique(EVP_MAC_fetch(nullptr, OSSL_MAC_NAME_HMAC, nullptr), &EVP_MAC_free);
    if (!mac)
        return {};

    const auto ctx = nx::wrapUnique(EVP_MAC_CTX_new(mac.get()), &EVP_MAC_CTX_free);
    if (!ctx)
        return {};

    const OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(
            OSSL_MAC_PARAM_DIGEST, const_cast<char*>(digestName), /*bsize*/ 0),
        OSSL_PARAM_construct_end(),
    };
    if (!EVP_MAC_init(
            ctx.get(), reinterpret_cast<const unsigned char*>(key.data()), key.size(), params))
    {
        return {};
    }

    for (const auto& part: messageParts)
    {
        if (!EVP_MAC_update(
                ctx.get(), reinterpret_cast<const unsigned char*>(part.data()), part.size()))
        {
            return {};
        }
    }

    Buffer result(EVP_MAX_MD_SIZE, 0);
    size_t len = 0;
    if (!EVP_MAC_final(
            ctx.get(), reinterpret_cast<unsigned char*>(result.data()), &len, result.size()))
    {
        return {};
    }

    result.resize(len);
    return result;
}

} // namespace

char encodeFiveBits(const char c)
{
    if (c < 26)
        return 'A' + c;
    if (c >= 26 && c <= 31)
        return '2' + c - 26;
    NX_ASSERT(false);
    return 0;
}

std::tuple<bool, char> decodeBase32Char(const char c)
{
    if (('A' <= c) && (c <= 'Z'))
        return {true, c - 'A'};
    if (('2' <= c) && (c <= '7'))
        return {true, c - '2' + 26};

    return {false, 0};
}

std::string encodeBlock(const std::string_view str)
{
    NX_ASSERT(str.size() <= 5);
    int64_t buf = 0;
    for (const auto c: str)
    {
        buf |= c;
        buf = buf << 8;
    }
    buf = buf >> 8;

    const int kResponseLen = 8;
    int curResponseLen = 8;
    if (str.size() < 5)
    {
        curResponseLen = str.size() * 8 / 5 + 1;
        buf = buf << (5 - (str.size() * 8 % 5));
    }
    std::string result;
    result.reserve(8);

    for (int i = 0; i < curResponseLen; ++i)
    {
        result.push_back(encodeFiveBits(buf & 0x1F));
        buf = buf >> 5;
    }
    std::reverse(result.begin(), result.end());
    result.resize(kResponseLen);
    std::fill(result.begin() + curResponseLen, result.end(), '=');
    return result;
}

std::string encodeToBase32(const std::string& str)
{
    int resultLenght = str.size() / 5 * 8;
    if (str.size() % 5 != 0)
        resultLenght += 8;
    std::string result;
    result.reserve(resultLenght);
    for (int i = 0; i <= (int) str.size() - 5; i += 5)
        result += encodeBlock(std::string_view(str.c_str() + i, 5));

    if (str.size() % 5)
    {
        result += encodeBlock(
            std::string_view(str.c_str() + str.size() - str.size() % 5, str.size() % 5));
    }
    return result;
}

std::tuple<bool, std::string> decodeBlock(const std::string_view str)
{
    if (str.size() != 8)
        return {false, ""};

    uint64_t buf = 0;
    int charNum = 0;
    for (; charNum < 8; ++charNum)
    {
        if (str[charNum] == '=')
            break;
        const auto [success, decodedChar] = decodeBase32Char(str[charNum]);
        if (!success)
            return {false, ""};
        buf = buf | decodedChar;
        buf = buf << 5;
    }
    if (charNum != 2 && charNum != 4 && charNum != 5 && charNum != 7 && charNum != 8)
        return {false, ""};
    int shift = charNum * 5 % 8; //< Number of bits added to form an integral number of 5-bit groups.
    int resultLen = charNum * 5 / 8;
    buf = buf >> 5 >> shift;
    std::string result;
    result.reserve(resultLen);
    for (int i = 0; i < resultLen; ++i)
    {
        result.push_back((unsigned char) buf);
        buf = buf >> 8;
    }
    std::reverse(result.begin(), result.end());
    return {true, result};
}

std::tuple<bool, std::string> decodeBase32(const std::string& str)
{
    if (str.size() % 8 != 0)
        return {false, ""};
    int resultLenght = str.size() / 8 * 5;
    std::string result;
    result.reserve(resultLenght);
    for (int i = 0; i <= (int) str.size() - 8; i += 8)
    {
        auto [success, blockResult] = decodeBlock(std::string_view(str.c_str() + i, 8));
        if (!success)
            return {false, ""};
        result += std::move(blockResult);
    }

    return {true, result};
}

Buffer hmacSha1(std::string_view key, std::string_view baseString)
{
    return hmacSha1(key, std::vector<std::string_view>{baseString});
}

Buffer hmacSha1(
    std::string_view key,
    const std::vector<std::string_view>& messageParts)
{
    return hmac(OSSL_DIGEST_NAME_SHA1, key, messageParts);
}

Buffer hmacSha256(std::string_view key, std::string_view baseString)
{
    return hmac(OSSL_DIGEST_NAME_SHA2_256, key, {baseString});
}


} // namespace nx::utils::auth
