// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <gtest/gtest.h>

#include <nx/utils/byte_stream/buffer_output_stream.h>
#include <nx/network/http/multipart_body_serializer.h>

namespace nx::network::http {

TEST(HttpMultipartBodySerializer, general)
{
    for (int i = 0; i < 2; ++i)
    {
        const bool closeMultipartBody = i == 1;

        auto bufferOutputStream = std::make_shared<nx::utils::bstream::BufferOutputStream>();
        MultipartBodySerializer serializer(
            "boundary",
            bufferOutputStream);

        nx::Buffer testData =
            "\r\n--boundary"
            "\r\n"
            "Content-Type: application/json\r\n"
            "\r\n"
            "1xxxxxxxxxxxxx2"
            "\r\n--boundary"
            "\r\n"
            "Content-Type: application/text\r\n"
            "\r\n"
            "3xxxxxx!!xxxxxxx4"
            "\r\n--boundary"
            "\r\n"
            "Content-Type: text/html\r\n"
            "Content-Length: 14\r\n"
            "\r\n"
            "5xxxxxxxxxxxx6";

        if (closeMultipartBody)
            testData += "\r\n--boundary--"; //terminating multipart body

        serializer.beginPart("application/json", nx::network::http::HttpHeaders(), nx::Buffer());
        serializer.writeData("1xxxxxxxxxxxxx2");
        serializer.beginPart("application/text", nx::network::http::HttpHeaders(), "3xxxxxx!");
        serializer.writeData("!xxxxxxx4");
        serializer.writeBodyPart("text/html", nx::network::http::HttpHeaders(), "5xxxxxxxxxxxx6");

        if (closeMultipartBody)
            serializer.writeEpilogue();

        ASSERT_EQ(testData, bufferOutputStream->buffer());
    }
}

TEST(HttpMultipartBodySerializer, contentTypeSubtypes)
{
    MultipartBodySerializer serializer(
        "boundary", std::make_shared<nx::utils::bstream::BufferOutputStream>());

    EXPECT_EQ("multipart/x-mixed-replace;boundary=boundary", serializer.contentType());
    EXPECT_EQ("multipart/form-data; boundary=boundary", serializer.formDataContentType());

    const header::ContentType formData(serializer.formDataContentType());
    EXPECT_EQ("multipart/form-data", formData.value);
    EXPECT_EQ("boundary", formData.boundary);
}

TEST(HttpMultipartBodySerializer, onlyEpilogue)
{
    auto bufferOutputStream = std::make_shared<nx::utils::bstream::BufferOutputStream>();
    MultipartBodySerializer serializer(
        "boundary",
        bufferOutputStream);

    nx::Buffer testData;
    testData += "\r\n--boundary--"; //terminating multipart body

    serializer.writeEpilogue();

    ASSERT_EQ(testData, bufferOutputStream->buffer());
}

} // namespace nx::network::http
