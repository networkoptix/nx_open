// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "uuid.h"

#include <array>
#include <optional>
#include <regex>
#include <type_traits>

#include <QtCore/QCryptographicHash>

#include <nx/reflect/json/deserializer.h>
#include <nx/utils/log/log_main.h>
#include <nx/utils/log/assert.h>

namespace {

constexpr std::size_t kUuidLength = 36; //< xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx
constexpr std::size_t kUuidWithBracesLength = kUuidLength + 2;

/** @return Value of the hex digit, or -1 if the character is not a hex digit. */
constexpr int hexDigitValue(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

using UuidBytes = std::array<uchar, 16>;

/**
 * Checks that the string is empty or is xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx, optionally enclosed
 * in braces. Unlike QUuid, rejects trailing characters and unpaired braces.
 * @param bytes If not null, receives the UUID bytes in big-endian order; all zeros for an empty
 *     string. Left partially filled if the check fails.
 */
bool parseUuidString(std::string_view data, UuidBytes* bytes)
{
    if (data.empty())
        return true;

    if (data.size() == kUuidWithBracesLength)
    {
        if (data.front() != '{' || data.back() != '}')
            return false;
        data = data.substr(1, kUuidLength);
    }

    if (data.size() != kUuidLength)
        return false;

    std::size_t digitCount = 0;
    for (std::size_t i = 0; i < kUuidLength; ++i)
    {
        if (i == 8 || i == 13 || i == 18 || i == 23)
        {
            if (data[i] != '-')
                return false;
            continue;
        }

        const int value = hexDigitValue(data[i]);
        if (value < 0)
            return false;

        if (bytes)
        {
            const int shift = digitCount % 2 == 0 ? 4 : 0;
            (*bytes)[digitCount / 2] |= static_cast<uchar>(value << shift);
        }
        ++digitCount;
    }

    return true;
}

bool parseUuidString(QStringView data, UuidBytes* bytes)
{
    // QChar::toLatin1() returns 0 for non-Latin-1 characters, which are rejected then.
    std::array<char, kUuidWithBracesLength> buffer;
    if (data.size() > static_cast<qsizetype>(buffer.size()))
        return false;

    for (qsizetype i = 0; i < data.size(); ++i)
        buffer[i] = data[i].toLatin1();

    return parseUuidString(
        std::string_view(buffer.data(), static_cast<std::size_t>(data.size())), bytes);
}

bool parseUuidString(const QByteArray& data, UuidBytes* bytes)
{
    return parseUuidString(
        std::string_view(data.constData(), static_cast<std::size_t>(data.size())), bytes);
}

/** @return Null QUuid if the string is empty, std::nullopt if it is not a UUID. */
template<typename String>
std::optional<QUuid> parseUuid(const String& data)
{
    UuidBytes bytes{};
    if (!parseUuidString(data, &bytes))
        return std::nullopt;
    return QUuid::fromBytes(bytes.data(), QSysInfo::BigEndian);
}

// Qt 6.8.0 broke or changed QUuid sorting order. This function implements the old behavior.
Qt::strong_ordering compare(const QUuid& left, const QUuid& right)
{
    if (const auto c = Qt::compareThreeWay(left.variant(), right.variant()); !is_eq(c))
        return c;
    if (const auto c = Qt::compareThreeWay(left.data1, right.data1); !is_eq(c))
        return c;
    if (const auto c = Qt::compareThreeWay(left.data2, right.data2); !is_eq(c))
        return c;
    if (const auto c = Qt::compareThreeWay(left.data3, right.data3); !is_eq(c))
        return c;

    int c = std::memcmp(left.data4, right.data4, sizeof(left.data4));
    return Qt::compareThreeWay(c, 0);
}

} // namespace

namespace nx {

Uuid::Uuid(const char* text)
{
    const auto data =
        text ? QByteArray::fromRawData(text, static_cast<qsizetype>(strlen(text))) : QByteArray();
    const auto id = parseUuid(data);
    NX_ASSERT(id, text);
    m_uuid = id ? *id : QUuid(data);
}

Uuid::Uuid(const QString& text)
{
    const auto id = parseUuid(QStringView(text));
    NX_ASSERT(id, text);
    m_uuid = id ? *id : QUuid(text);
}

Uuid::Uuid(const QByteArray& text)
{
    const auto id = parseUuid(text);
    NX_ASSERT(id, text);
    m_uuid = id ? *id : QUuid(text);
}

Uuid::Uuid(const std::string& text)
{
    const auto id = parseUuid(std::string_view(text));
    NX_ASSERT(id, text);
    m_uuid = id ? *id : QUuid(QByteArray::fromStdString(text));
}

Uuid::Uuid(const QUuid& uuid): m_uuid(uuid)
{
}

bool Uuid::isUuidString(const QByteArray& data)
{
    return parseUuidString(data, /*bytes*/ nullptr);
}

bool Uuid::isUuidString(const QString& data)
{
    return parseUuidString(QStringView(data), /*bytes*/ nullptr);
}

bool Uuid::isUuidString(const std::string& data)
{
    return parseUuidString(std::string_view(data), /*bytes*/ nullptr);
}

bool Uuid::isUuidString(std::string_view data)
{
    return parseUuidString(data, /*bytes*/ nullptr);
}

inline bool validateUuid(const std::string& s) {
    static const std::regex uuid_regex(
        "^\\{?[0-9a-f]{8}-[0-9a-f]{4}-[0-5][0-9a-f]{3}-[089ab][0-9a-f]{3}-[0-9a-f]{12}\\}?$",
        std::regex_constants::icase
    );
    return std::regex_match(s, uuid_regex);
}

bool Uuid::isValidUuidString(const QByteArray& data)
{
    return validateUuid(std::string(data));
}

bool Uuid::isValidUuidString(const QString& data)
{
    return validateUuid(data.toStdString());
}

bool Uuid::isValidUuidString(const std::string& data)
{
    return validateUuid(data);
}

bool Uuid::isValidUuidString(std::string_view data)
{
    return validateUuid(std::string(data));
}

const QUuid& Uuid::getQUuid() const
{
    return m_uuid;
}

bool Uuid::isNull() const
{
    return m_uuid.isNull();
}

const QByteArray Uuid::toByteArray(QUuid::StringFormat format) const
{
    return m_uuid.toByteArray(format);
}

const QByteArray Uuid::toRfc4122() const
{
    return m_uuid.toRfc4122();
}

const QString Uuid::toString(QUuid::StringFormat format) const
{
    return m_uuid.toString(format);
}

QString Uuid::toSimpleString() const
{
    return m_uuid.toString(QUuid::WithoutBraces);
}

QByteArray Uuid::toSimpleByteArray() const
{
    return m_uuid.toByteArray(QUuid::WithoutBraces);
}

std::string Uuid::toStdString(QUuid::StringFormat format) const
{
    const auto& byteArray = toByteArray(format);
    return std::string(byteArray.constData(), byteArray.size());
}

std::string Uuid::toSimpleStdString() const
{
    return toSimpleByteArray().toStdString();
}

QUuid Uuid::toQUuid() const
{
    return m_uuid;
}

std::optional<std::chrono::milliseconds> Uuid::timeSinceEpoch() const
{
    if (m_uuid.version() != QUuid::UnixEpoch)
        return {};
    uint64_t msNumber = (uint64_t(m_uuid.data1) << 16) | m_uuid.data2;
    return std::chrono::milliseconds(msNumber);
}

std::strong_ordering Uuid::operator<=>(const Uuid& other) const
{
    const Qt::strong_ordering ord = compare(m_uuid, other.m_uuid);
    #if defined(ANDROID) || defined(__ANDROID__)
        // Android does not support conversions between Qt and std orderings.
        std::strong_ordering result = std::strong_ordering::equivalent;
        if (ord == Qt::strong_ordering::less)
            result = std::strong_ordering::less;
        else if (ord == Qt::strong_ordering::equivalent)
            result = std::strong_ordering::equivalent;
        else if (ord == Qt::strong_ordering::equal)
            result = std::strong_ordering::equal;
        else if (ord == Qt::strong_ordering::greater)
            result = std::strong_ordering::greater;
        else
            NX_ERROR(this, "Impossible Qt::strong_ordering value");
    #else
        std::strong_ordering result = static_cast<std::strong_ordering>(ord);
    #endif
    return result;
}

Uuid Uuid::fromRfc4122(const QByteArray& bytes)
{
    Uuid _uuid;
    _uuid.m_uuid = QUuid::fromRfc4122(bytes);
    return _uuid;
}

Uuid Uuid::fromHardwareId(const QString& hwid)
{
    if (hwid.length() != 34)
        return Uuid();

    return Uuid(QString::fromLatin1("%1-%2-%3-%4-%5")
        .arg(hwid.mid(2, 8)).arg(hwid.mid(10, 4)).arg(hwid.mid(14, 4))
        .arg(hwid.mid(18, 4)).arg(hwid.mid(22, 12)));
}

Uuid Uuid::createUuid()
{
    Uuid _uuid;
    _uuid.m_uuid = QUuid::createUuid();
    return _uuid;
}

Uuid Uuid::fromStringSafe(const QString& uuid)
{
    return Uuid(QUuid(uuid));
}

Uuid Uuid::fromStringSafe(const QByteArray& uuid)
{
    return Uuid(QUuid(uuid));
}

Uuid Uuid::fromStringSafe(const char* uuid)
{
    return Uuid(QUuid(uuid));
}

Uuid Uuid::fromStringSafe(std::string_view uuid)
{
    return fromStringSafe(QByteArray::fromRawData(uuid.data(), (int) uuid.size()));
}

Uuid Uuid::fromArbitraryData(const QByteArray& data)
{
    QCryptographicHash md5Hash(QCryptographicHash::Md5);
    md5Hash.addData(data);
    QByteArray bytes = md5Hash.result();
    return fromRfc4122(bytes);
}

Uuid Uuid::fromArbitraryData(const QString& data)
{
    return fromArbitraryData(data.toUtf8());
}

Uuid Uuid::fromArbitraryData(std::string_view data)
{
    return fromArbitraryData(QByteArray::fromRawData(data.data(), (int) data.size()));
}

Uuid Uuid::createUuidFromPool(const QUuid &baseId, uint offset)
{
    static_assert(
        sizeof(uint) <= sizeof(decltype(QUuid::data1)),
        "Offset type must be not greater than storage field size.");
    QUuid result = baseId;
    result.data1 += offset;
    return Uuid(result);
}

Uuid Uuid::createUuidV7(std::chrono::milliseconds timeSinceEpoch)
{
    Uuid result;
    result.m_uuid = QUuid::createUuidV7();
    uint64_t msNumber = timeSinceEpoch.count();
    // Do the same is in https://code.qt.io/cgit/qt/qtbase.git/tree/src/corelib/plugin/quuid_p.h
    // Counter part of the time is from qt system_clock nanosec part is left as is.
    result.m_uuid.data1 = (uint) (msNumber >> 16);
    result.m_uuid.data2 = (ushort) msNumber;
    return result;
}

Uuid Uuid::fromString(std::string_view value)
{
    return Uuid::fromStringSafe(value);
}

std::optional<Uuid> Uuid::parse(std::string_view str)
{
    if (const auto id = parseUuid(str))
        return Uuid(*id);
    return std::nullopt;
}

std::optional<Uuid> Uuid::parse(const QString& str)
{
    if (const auto id = parseUuid(QStringView(str)))
        return Uuid(*id);
    return std::nullopt;
}

QString changedGuidByteOrder(const QString& guid)
{
    if (guid.length() != 36)
        return guid;

    QString result(guid);

    int replace[] = { 6, 7, 4, 5, 2, 3, 0, 1, 8, 11, 12, 9, 10, 13, 16, 17, 14, 15 };
    int max = sizeof(replace) / sizeof(replace[0]);
    for (int i = 0; i < max; i++)
        result[i] = guid[replace[i]];

    return result;
}

QDataStream& operator<<(QDataStream& s, const Uuid& id)
{
    return s << id.getQUuid();
}

QDebug operator<<(QDebug dbg, const Uuid& id)
{
    return dbg << id.getQUuid();
}

QDataStream& operator>>(QDataStream& s, Uuid& id)
{
    return s >> id.m_uuid;
}

nx::reflect::DeserializationResult deserialize(
    const nx::reflect::json::DeserializationContext& context, Uuid* data)
{
    if (!context.value.IsString())
    {
        return {false,
            "String value is expected",
            nx::reflect::json_detail::getStringRepresentation(context.value)};
    }

    const auto id =
        Uuid::parse(std::string_view{context.value.GetString(), context.value.GetStringLength()});
    if (!id)
    {
        return {
            false, "Not a UUID", nx::reflect::json_detail::getStringRepresentation(context.value)};
    }

    *data = *id;
    return {};
}

} // namespace nx
