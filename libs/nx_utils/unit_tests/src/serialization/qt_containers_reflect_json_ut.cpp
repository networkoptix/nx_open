// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <set>

#include <gtest/gtest.h>

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QVector>

#include <nx/reflect/instrument.h>
#include <nx/reflect/json.h>
#include <nx/utils/json/qt_containers_reflect.h>
#include <nx/utils/string.h>
#include <nx/utils/uuid.h>

namespace test {

class QtContainersNxReflectSupport:
    public ::testing::Test
{
protected:
    template<typename T>
    void assertWorks(const T& v, const std::string& expectedJson)
    {
        const auto serialized = nx::reflect::json::serialize(v);
        ASSERT_EQ(expectedJson, serialized);

        const auto [deserialized, result] = nx::reflect::json::deserialize<T>(serialized);
        ASSERT_TRUE(result);
        ASSERT_EQ(v, deserialized);
    }
};

namespace {

template<typename T>
struct Foo
{
    T v;

    bool operator==(const Foo& other) const { return v == other.v; }
};

NX_REFLECTION_INSTRUMENT_TEMPLATE(Foo, (v))

} // namespace

//-------------------------------------------------------------------------------------------------

namespace {
using FooVector = Foo<QVector<std::string>>;
} // namespace

TEST_F(QtContainersNxReflectSupport, QVector)
{
    FooVector foo{{"1", "2", "3"}};
    assertWorks(foo, R"({"v":["1","2","3"]})");
    assertWorks(foo.v, R"(["1","2","3"])");

    assertWorks(FooVector{}, "{\"v\":[]}");
    assertWorks(FooVector{}.v, "[]");
}

//-------------------------------------------------------------------------------------------------

namespace {
using FooList = Foo<QList<std::string>>;
} // namespace

TEST_F(QtContainersNxReflectSupport, QList)
{
    FooList foo{{"1", "2", "3"}};
    assertWorks(foo, R"({"v":["1","2","3"]})");
    assertWorks(foo.v, R"(["1","2","3"])");

    assertWorks(FooList{}, "{\"v\":[]}");
    assertWorks(FooList{}.v, "[]");
}

//-------------------------------------------------------------------------------------------------

namespace {
using FooSet = Foo<QSet<QString>>;
} // namespace

TEST_F(QtContainersNxReflectSupport, QSet)
{
    FooSet foo{{"3", "1", "2"}};

    // QSet is a hash table, but its elements are written in sorted order.
    assertWorks(foo, R"({"v":["1","2","3"]})");
    assertWorks(foo.v, R"(["1","2","3"])");
}

TEST_F(QtContainersNxReflectSupport, QSet_of_uuids_is_serialized_in_sorted_order)
{
    QSet<nx::Uuid> unordered;
    std::set<nx::Uuid> ordered;
    for (int i = 0; i < 64; ++i)
    {
        const auto id = nx::Uuid::createUuid();
        unordered.insert(id);
        ordered.insert(id);
    }

    ASSERT_EQ(nx::reflect::json::serialize(ordered), nx::reflect::json::serialize(unordered));
}

//-------------------------------------------------------------------------------------------------

namespace {
using FooMap = Foo<QMap<QString, QList<int>>>;
} // namespace

TEST_F(QtContainersNxReflectSupport, QMap)
{
    FooMap foo{ {{"1", {11,12,13}}, {"2", {21,22,23}}, {"3",{31,32,33}}} };

    assertWorks(foo, R"({"v":{"1":[11,12,13],"2":[21,22,23],"3":[31,32,33]}})");
    assertWorks(foo.v, R"({"1":[11,12,13],"2":[21,22,23],"3":[31,32,33]})");
}

//-------------------------------------------------------------------------------------------------

namespace {
using FooHash = Foo<QHash<QString, QString>>;
} // namespace

TEST_F(QtContainersNxReflectSupport, QHash)
{
    FooHash foo{{{"3", "v3"}, {"1", "v1"}, {"2", "v2"}}};

    // QHash is a hash table, but its entries are written in key order.
    const std::string hashStr = R"({"1":"v1","2":"v2","3":"v3"})";
    assertWorks(foo.v, hashStr);
    assertWorks(foo, "{\"v\":" + hashStr + "}");
}

TEST_F(QtContainersNxReflectSupport, QHash_is_serialized_in_key_order)
{
    QHash<QString, int> unordered;
    QMap<QString, int> ordered;
    for (int i = 0; i < 64; ++i)
    {
        const auto key = QString::number(i * 7919 % 100003);
        unordered.insert(key, i);
        ordered.insert(key, i);
    }

    ASSERT_EQ(nx::reflect::json::serialize(ordered), nx::reflect::json::serialize(unordered));
}

} // namespace test
