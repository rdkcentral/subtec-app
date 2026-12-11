/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2021 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
*/
#include <sstream>
#include <algorithm>

#include <cppunit/extensions/HelperMacros.h>
#include <cppunit/TestCase.h>

#include <LineBuilder.hpp>
#include <WebVTTDocument.hpp>
#include <WebVTTCue.hpp>
#include <Constants.hpp>

using namespace subttxrend::webvttengine;
using namespace subttxrend::webvttengine::linebuilder;

class LineBuilderTest : public CppUnit::TestFixture {

CPPUNIT_TEST_SUITE(LineBuilderTest);
CPPUNIT_TEST(TestLineBuilder);
CPPUNIT_TEST(TestFontSizes);
CPPUNIT_TEST(TestLineBreaking);
CPPUNIT_TEST(TestStyleTags);
CPPUNIT_TEST(TestColorTags);
CPPUNIT_TEST(TestNestedTags);
CPPUNIT_TEST(TestEscapedCharacters);
CPPUNIT_TEST(TestRegionHandling);
CPPUNIT_TEST(TestRegionScrollUp);
CPPUNIT_TEST(TestRegionLineLimit);
CPPUNIT_TEST(TestZeroWidthCueFallback);
CPPUNIT_TEST(TestZeroWidthRegionFallback);
CPPUNIT_TEST(TestOpacityAndEdgeColor);
CPPUNIT_TEST(TestUnknownStyleFallback);
CPPUNIT_TEST(TestUndefinedRegion);
CPPUNIT_TEST_SUITE_END();

public:
    void setUp()
    {

    }

    void tearDown()
    {

    }

    /**
     * @brief Build output lines test helper function.
     *
     * @param builder
     *      LineBuilder instance.
     * @param stream
     *      WebVTT data stream.
     * @return
     *      Line list.
    */
    std::list<Line> buildOutputLines(LineBuilder &builder, std::istringstream &stream)
    {
        return buildOutputLines(builder, stream, false);
    }

    std::list<Line> buildOutputLines(LineBuilder &builder, std::istringstream &stream, bool includeRegions)
    {
        CueList cueList;
        CueSharedList sh_list;
        WebVTTDocument documentParser;
        RegionMap regionMap;

        std::tie(cueList, regionMap) = documentParser.parseCueList(stream, 0);
        std::for_each(cueList.begin(), cueList.end(), [&sh_list](CuePtr &unique_ptr) {
            sh_list.emplace_back(static_cast<CueSharedPtr>(std::move(unique_ptr)));
        });
        return builder.buildOutputLines(sh_list, includeRegions ? regionMap : RegionMap{});
    }

    /**
     * @brief Render output lines into a string for testing.
     *
     * @param output
     *      Output lines.
     * @return
     *      Test string.
     */
    std::string renderOutputLines(std::list<Line> &output)
    {
        std::string rendered;

        for (auto &line : output)
        {
            bool firstInLine = true;
            for (auto &token : line.tokenVector)
            {
                if (firstInLine)
                {
                    firstInLine = false;
                }
                else
                {
                    /* Separate tokens with a space. */
                    rendered.append(" ");
                }

                rendered.append(token.token->mStr);
            }

            /* End lines with a newline. */
            rendered.append("\n");
        }

        return rendered;
    }

    const Token* findToken(const std::list<Line> &output, const std::string &text)
    {
        for (const auto &line : output)
        {
            for (const auto &token : line.tokenVector)
            {
                if (token.token->mStr == text)
                {
                    return &token;
                }
            }
        }

        return nullptr;
    }

    void TestLineBuilder()
    {
std::istringstream origin_top_left(
            R"(WEBVTT
X-TIMESTAMP-MAP=MPEGTS:00000,LOCAL:00:00:00

00:01:31.000 --> 00:01:33.000 align:start line:0%
English subtitle 16 -Unforced- (00:01:31.000)
align:start line:0

)");
        Converter converter{1920, 1080};
        LineBuilder builder{1920, 1080};
        auto line_height_pixels = converter.lineHeightPixels();
        auto output = buildOutputLines(builder, origin_top_left);

        CPPUNIT_ASSERT_EQUAL(std::size_t{2}, output.size());
        Line line_one = output.front();
        Line line_two = output.back();
        CPPUNIT_ASSERT_EQUAL(converter.screenPaddingWidthPixels(), line_one.lineRectangle.m_x);
        CPPUNIT_ASSERT_EQUAL(converter.screenPaddingHeightPixels(), line_one.lineRectangle.m_y);
        
std::istringstream auto_line_align_left(
            R"(WEBVTT
X-TIMESTAMP-MAP=MPEGTS:00000,LOCAL:00:00:00

00:01:31.000 --> 00:01:33.000 align:start
English subtitle 16 -Unforced- (00:01:31.000)
align:start line:0

)");
        builder = LineBuilder(1920, 1080);
        output = buildOutputLines(builder, auto_line_align_left);

        CPPUNIT_ASSERT_EQUAL(std::size_t{2}, output.size());
        line_one = output.front();
        line_two = output.back();
        CPPUNIT_ASSERT_EQUAL(converter.screenPaddingWidthPixels(), line_one.lineRectangle.m_x);

std::istringstream auto_line_align_center(
            R"(WEBVTT
X-TIMESTAMP-MAP=MPEGTS:00000,LOCAL:00:00:00

00:01:31.000 --> 00:01:33.000
1234567890
default settings
blahdeblah

)");
        builder = LineBuilder(1920, 1080);
        output = buildOutputLines(builder, auto_line_align_center);

        CPPUNIT_ASSERT_EQUAL(std::size_t{3}, output.size());
        line_one = output.front();
        line_two = output.back();
        // CPPUNIT_ASSERT_EQUAL((1920 / 2), line_one.lineRectangle.m_x);
        // CPPUNIT_ASSERT_EQUAL(1080 - (line_height_pixels * 3), line_one.lineRectangle.m_y);

std::istringstream auto_empty(
            R"(WEBVTT
X-TIMESTAMP-MAP=MPEGTS:00000,LOCAL:00:00:00

00:01:31.000 --> 00:01:33.000

)");
        builder = LineBuilder(1920, 1080);
        output = buildOutputLines(builder, auto_empty);

        CPPUNIT_ASSERT_EQUAL(std::size_t{0}, output.size());

std::istringstream origin_top_left_empty(
            R"(WEBVTT
X-TIMESTAMP-MAP=MPEGTS:00000,LOCAL:00:00:00

00:01:31.000 --> 00:01:33.000 align:start line:0%

)");
        builder = LineBuilder(1920, 1080);
        output = buildOutputLines(builder, origin_top_left_empty);

        CPPUNIT_ASSERT_EQUAL(std::size_t{0}, output.size());
    }

    void TestFontSizes()
    {
        // Test with different font sizes.
        const WebVTTAttributes::FontSize fontSizes[] =
        {
            WebVTTAttributes::FontSize::SMALL,
            WebVTTAttributes::FontSize::MEDIUM,
            WebVTTAttributes::FontSize::LARGE,
            WebVTTAttributes::FontSize::EXTRA_LARGE
        };

        for (const auto fontSize : fontSizes)
        {
            WebVTTConfig config;
            WebVTTAttributes attributes;
            attributes.setInteger(WebVTTAttributes::AttributeType::FONT_SIZE, static_cast<uint32_t>(fontSize));
            LineBuilder builder{1920, 1080, config, attributes};
            Converter converter{1920, 1080, config, attributes};
            const auto viewportHeight = converter.height();
            const auto padding = converter.screenPaddingHeightPixels();
            const auto topPosition = converter.topPositioningPixels();
            const auto lineHeight = converter.lineHeightPixels();

            // Parse the WebVTT data.
std::istringstream auto_line(
            R"(WEBVTT

00:01:31.000 --> 00:01:33.000
1234567890

)");
            auto output = buildOutputLines(builder, auto_line);

            CPPUNIT_ASSERT_EQUAL(std::size_t{1}, output.size());

            // Verify that the line position (including padding) is as expected.
            Line line = output.front();
            auto expectedTopPosition = topPosition + padding;
            CPPUNIT_ASSERT_EQUAL(expectedTopPosition, line.lineRectangle.m_y);

            // Verify the line height.
            CPPUNIT_ASSERT_EQUAL(lineHeight, line.lineRectangle.m_h);

            // Parse the WebVTT data where the bottom line is specified.
std::istringstream bottom_line(
            R"(WEBVTT

00:01:31.000 --> 00:01:33.000 line:-1
1234567890

)");
            builder = LineBuilder{1920, 1080, config, attributes};
            output = buildOutputLines(builder, bottom_line);

            CPPUNIT_ASSERT_EQUAL(std::size_t{1}, output.size());

            // Verify that the line position (including padding) is as expected i.e.
            // the topPositioning value is ignored as the line is specified.
            line = output.front();
            expectedTopPosition = (viewportHeight - lineHeight) + padding;
            CPPUNIT_ASSERT_EQUAL(expectedTopPosition, line.lineRectangle.m_y);

            // Verify the line height.
            CPPUNIT_ASSERT_EQUAL(lineHeight, line.lineRectangle.m_h);

            // Parse the WebVTT data where the cue is empty.
std::istringstream auto_empty(
            R"(WEBVTT

00:01:31.000 --> 00:01:33.000

)");
            builder = LineBuilder{1920, 1080, config, attributes};
            output = buildOutputLines(builder, auto_empty);

            CPPUNIT_ASSERT_EQUAL(std::size_t{0}, output.size());
        }
    }

    /**
     * @brief Test line breaking
     */
    void TestLineBreaking()
    {
        static struct
        {
            std::string webvtt_data;
            std::string expected_rendering;
        } test_data[] =
        {
            /* Simple test case. */
            {
                R"(WEBVTT

00:01:31.000 --> 00:01:33.000
1234567890

)",
                "1234567890\n"
            },

            /* Multiple lines. */
            {
                R"(WEBVTT

00:01:31.000 --> 00:01:33.000
1234567890
12345 67890

)",
                "1234567890\n12345 67890\n"
            },

            /* Line break due to reduced width.
             *
             * The mock prerendered font characters are 20 pixels wide so 9 can
             * fit in a box of width 10% of 1920 pixels. The cue line will be
             * broken at the space.
             */
            {
                R"(WEBVTT

00:01:00.000 --> 00:01:10.000 size:10%
12345 67890

)",
                "12345\n67890\n"
            },

            /* Overflow due to reduced width.
             *
             * The mock prerendered font characters are 20 pixels wide so 9 can
             * fit in a box of width 10% of 1920 pixels. The overflowing cue
             * line will not be broken or moved onto a new line.
             */
            {
                R"(WEBVTT

00:01:00.000 --> 00:01:10.000 size:10%
1234567890

)",
                "1234567890\n"
            }
        };

        for (const auto &test_case : test_data)
        {
            LineBuilder builder{1920, 1080};
            std::istringstream stream(test_case.webvtt_data);
            auto output = buildOutputLines(builder, stream);
            std::string rendered = renderOutputLines(output);
            CPPUNIT_ASSERT_EQUAL(test_case.expected_rendering, rendered);
        }
    }

    void TestStyleTags() {
        // Bold, Italic, Underline, Color
        std::istringstream style_cue(R"(WEBVTT

00:01:00.000 --> 00:01:10.000
<b>bold</b> <i>italic</i> <u>underline</u> <c.red>red</c>
)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, style_cue);
        auto boldToken = findToken(output, "bold");
        auto italicToken = findToken(output, "italic");
        auto underlineToken = findToken(output, "underline");
        auto redToken = findToken(output, "red");

        CPPUNIT_ASSERT(boldToken != nullptr);
        CPPUNIT_ASSERT(italicToken != nullptr);
        CPPUNIT_ASSERT(underlineToken != nullptr);
        CPPUNIT_ASSERT(redToken != nullptr);
        CPPUNIT_ASSERT_EQUAL(Style::FontStyleType::kBold, boldToken->style.fontStyle());
        CPPUNIT_ASSERT_EQUAL(Style::FontStyleType::kItalic, italicToken->style.fontStyle());
        CPPUNIT_ASSERT_EQUAL(Style::FontStyleType::kUnderline, underlineToken->style.fontStyle());
        CPPUNIT_ASSERT(Style::kRed == redToken->style.textColour());
    }

    void TestColorTags() {
        // Color and background color
        std::istringstream color_cue(R"(WEBVTT

00:01:00.000 --> 00:01:10.000
<c.lime.bg_red>lime on red</c>
)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, color_cue);
        const std::string texts[] = {"lime", "on", "red"};

        for (const auto &text : texts)
        {
            const auto *token = findToken(output, text);
            CPPUNIT_ASSERT(token != nullptr);
            CPPUNIT_ASSERT(Style::kLime == token->style.textColour());
            CPPUNIT_ASSERT(Style::kRed == token->style.bgColour());
        }
    }

    void TestNestedTags() {
        // Nested tags should propagate both font style and color to all tokens.
        std::istringstream nested_cue(R"(WEBVTT

00:01:00.000 --> 00:01:10.000
<b><c.red>red bold</c></b>
)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, nested_cue);
        const std::string texts[] = {"red", "bold"};

        for (const auto &text : texts)
        {
            const auto *token = findToken(output, text);
            CPPUNIT_ASSERT(token != nullptr);
            CPPUNIT_ASSERT_EQUAL(Style::FontStyleType::kBold, token->style.fontStyle());
            CPPUNIT_ASSERT(Style::kRed == token->style.textColour());
        }
    }

    void TestEscapedCharacters() {
        // HTML-escaped characters
        std::istringstream esc_cue(R"(WEBVTT

00:01:00.000 --> 00:01:10.000
&lt;tag&gt; &amp; &quot;test&quot; &apos;ok&apos;
)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, esc_cue);
        std::string rendered = renderOutputLines(output);
        CPPUNIT_ASSERT_EQUAL(std::string("<tag> & \"test\" 'ok'\n"), rendered);
    }

    void TestRegionHandling() {
        // Region handling (basic)
        std::istringstream region_cue(R"(WEBVTT

REGION
id:region1
width:50%
lines:3
regionanchor:0%,100%
viewportanchor:10%,90%
scroll:up

00:01:00.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
Regioned text
)");
        LineBuilder builder{1920, 1080};
        Converter converter{1920, 1080};
        auto output = buildOutputLines(builder, region_cue, true);
        CPPUNIT_ASSERT_MESSAGE("Region cue should produce output", !output.empty());
        CPPUNIT_ASSERT_EQUAL(std::size_t{1}, output.size());

        const auto &line = output.front();
        const auto expectedX = converter.vwToWidthPixels(1000) + converter.screenPaddingWidthPixels();
        const auto expectedY = converter.vhToHeightPixels(9000 - converter.lineHeightVh());
        CPPUNIT_ASSERT_EQUAL(expectedX, line.lineRectangle.m_x);
        CPPUNIT_ASSERT_EQUAL(expectedY, line.lineRectangle.m_y);
    }

    void TestRegionScrollUp() {
        // Region scroll-up should keep the newest lines when the line limit is exceeded.
        std::istringstream region_cue(R"(WEBVTT

REGION
id:region1
width:50%
lines:2
regionanchor:0%,100%
viewportanchor:10%,90%
scroll:up

00:01:00.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
one

00:01:01.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
two

00:01:02.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
three
)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, region_cue, true);
        std::string rendered = renderOutputLines(output);

        CPPUNIT_ASSERT_EQUAL(std::size_t{2}, output.size());
        CPPUNIT_ASSERT_EQUAL(std::string("two\nthree\n"), rendered);
    }

    void TestRegionLineLimit() {
        // Region without scroll should stop once the line limit is reached.
        std::istringstream region_cue(R"(WEBVTT

REGION
id:region1
width:50%
lines:2
regionanchor:0%,100%
viewportanchor:10%,90%

00:01:00.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
one

00:01:01.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
two

00:01:02.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
three
)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, region_cue, true);
        std::string rendered = renderOutputLines(output);

        CPPUNIT_ASSERT_EQUAL(std::size_t{2}, output.size());
        CPPUNIT_ASSERT_EQUAL(std::string("three\ntwo\n"), rendered);
        CPPUNIT_ASSERT(rendered.find("one") == std::string::npos);
    }

    void TestZeroWidthCueFallback() {
        std::istringstream zero_width_cue(R"(WEBVTT

00:01:00.000 --> 00:01:10.000 align:start position:0% size:0%
1234567890

)");
        LineBuilder builder{1920, 1080};
        Converter converter{1920, 1080};
        auto output = buildOutputLines(builder, zero_width_cue);
        std::string rendered = renderOutputLines(output);

        CPPUNIT_ASSERT_EQUAL(std::size_t{1}, output.size());
        CPPUNIT_ASSERT_EQUAL(std::string("1234567890\n"), rendered);

        const auto &line = output.front();
        CPPUNIT_ASSERT_EQUAL(0, converter.vwToWidthPixels(0));
        CPPUNIT_ASSERT_EQUAL(converter.screenPaddingWidthPixels(), line.lineRectangle.m_x);
        CPPUNIT_ASSERT(line.lineWidth > 0);
        CPPUNIT_ASSERT(line.lineRectangle.m_w > 0);
        CPPUNIT_ASSERT(line.lineRectangle.m_w > converter.vwToWidthPixels(0));
    }

    void TestZeroWidthRegionFallback() {
        std::istringstream zero_width_region(R"(WEBVTT

REGION
id:region1
width:0%
lines:3
regionanchor:0%,100%
viewportanchor:10%,90%

00:01:00.000 --> 00:01:10.000 region:region1 align:start position:0% size:100%
1234567890
)");
        LineBuilder builder{1920, 1080};
        Converter converter{1920, 1080};
        auto output = buildOutputLines(builder, zero_width_region, true);
        std::string rendered = renderOutputLines(output);

        CPPUNIT_ASSERT_EQUAL(std::size_t{1}, output.size());
        CPPUNIT_ASSERT_EQUAL(std::string("1234567890\n"), rendered);

        const auto &line = output.front();
        const auto expectedX = converter.vwToWidthPixels(1000) + converter.screenPaddingWidthPixels();
        CPPUNIT_ASSERT_EQUAL(expectedX, line.lineRectangle.m_x);
        CPPUNIT_ASSERT(line.lineWidth > 0);
        CPPUNIT_ASSERT(line.lineRectangle.m_w > 0);
        CPPUNIT_ASSERT(line.lineRectangle.m_w > converter.vwToWidthPixels(0));
    }

    void TestOpacityAndEdgeColor() {
        // Opacity and edge color via attributes
        WebVTTConfig config;
        WebVTTAttributes attributes;
        attributes.setInteger(WebVTTAttributes::AttributeType::FONT_OPACITY, static_cast<uint32_t>(WebVTTAttributes::Opacity::TRANSLUCENT));
        attributes.setInteger(WebVTTAttributes::AttributeType::EDGE_COLOR, 0xFF00FF00); // ARGB green
        LineBuilder builder{1920, 1080, config, attributes};
        std::istringstream cue(R"(WEBVTT

00:01:00.000 --> 00:01:10.000
Opacity and edge color
)");
        auto output = buildOutputLines(builder, cue);
        auto opacityToken = findToken(output, "Opacity");

        CPPUNIT_ASSERT(opacityToken != nullptr);
        CPPUNIT_ASSERT(subttxrend::gfx::ColorArgb(100, 255, 255, 255) == opacityToken->style.textColour());
        CPPUNIT_ASSERT(subttxrend::gfx::ColorArgb(255, 0, 255, 0) == opacityToken->style.edgeColour());
    }

    void TestUnknownStyleFallback() {
        // Unknown style should fallback gracefully
        std::istringstream unknown_style(R"(WEBVTT

00:01:00.000 --> 00:01:10.000
<foo>unknown</foo>
)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, unknown_style);
        std::string rendered = renderOutputLines(output);
        CPPUNIT_ASSERT(rendered.find("unknown") != std::string::npos);
    }

    /**
     * @brief Test that cues with an undefined region are positioned together
     *        with cues without a region
     */
    void TestUndefinedRegion()
    {
        std::istringstream stream(
            R"(WEBVTT

00:01:31.000 --> 00:01:33.000
first

00:01:31.000 --> 00:01:33.000 region:undefined
second

)");
        LineBuilder builder{1920, 1080};
        auto output = buildOutputLines(builder, stream);

        CPPUNIT_ASSERT_EQUAL(std::size_t{2}, output.size());
        CPPUNIT_ASSERT_EQUAL(std::string("first\nsecond\n"), renderOutputLines(output));
        CPPUNIT_ASSERT(output.front().lineRectangle.m_y != output.back().lineRectangle.m_y);
    }
};

CPPUNIT_TEST_SUITE_REGISTRATION(LineBuilderTest);
