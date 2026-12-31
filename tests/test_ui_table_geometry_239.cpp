#include "../code/uilib/uilistctrl_geometry.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

static bool Equal(float a, float b)
{
    return std::fabs(a - b) < 0.00001f;
}

int main()
{
    for (float scale : {1.0f, 1.25f, 2.0f}) {
        for (int fontHeight : {12, 20}) {
            const int rowHeight = UIListCtrlRowHeight(fontHeight, scale);
            const UIRect2D row(0, 40, 100, rowHeight);
            const float textTop = UIListCtrlTextY(row, fontHeight, scale) * scale;
            CHECK(rowHeight > fontHeight);
            CHECK(Equal(textTop - row.pos.y, row.getMaxY() - (textTop + fontHeight)));
        }
    }

    // A scoreboard has no scrollbar. All players must still fit before adding space.
    CHECK(UIListCtrlFitPadding(384 - 32 * 12, 32, 4) == 0);
    CHECK(UIListCtrlFitPadding(384 - 28 * 12, 28, 4) == 1);
    CHECK(UIListCtrlFitPadding(384 - 20 * 12, 20, 4) == 4);
    CHECK(UIListCtrlFitPadding(384, 0, 4) == 4);
    CHECK(UIListCtrlRowHeight(12, 1.0f) == 16);
    CHECK(UIListCtrlRowHeight(20, 1.0f) == 24);
    CHECK(UIListCtrlRowHeight(18, 1.5f) == 24);

    const int rowHeights[] = {16, 24, 16};
    const auto heightAt = [&rowHeights](int item) { return rowHeights[item - 1]; };
    CHECK(UIListCtrlItemAtY(23, 24, 1, 3, heightAt) == 1);
    CHECK(UIListCtrlItemAtY(40, 24, 1, 3, heightAt) == 2);
    CHECK(UIListCtrlItemAtY(63, 24, 1, 3, heightAt) == 2);
    CHECK(UIListCtrlItemAtY(64, 24, 1, 3, heightAt) == 3);
    CHECK(UIListCtrlItemAtY(64, 40, 2, 3, heightAt) == 3);

    const UIRect2D wide(10, 4, 80, 16);
    const UIRect2D wideText = UIListCtrlTextRect(wide, 1.5f);
    CHECK(Equal(wideText.pos.x, 13));
    CHECK(Equal(wideText.size.width, 74));
    CHECK(Equal(wideText.pos.y, wide.pos.y));
    CHECK(Equal(wideText.size.height, wide.size.height));

    for (float scale : {1.0f, 1.5f, 2.0f}) {
        const UIRect2D narrow(10, 4, 3, 16);
        const UIRect2D text = UIListCtrlTextRect(narrow, scale);
        CHECK(Equal(text.pos.x, 11));
        CHECK(Equal(text.size.width, 1));
        CHECK(Equal(text.getMaxX(), 12));
    }
    CHECK(Equal(UIListCtrlTextRect(UIRect2D(10, 4, 0, 16), 2.0f).size.width, 0));

    const UIRect2D widget(100, 50, 60, 40);
    const UIRect2D visible(110, 55, 40, 30);
    const UIRect2D clippedLeft = UIListCtrlClipRect(widget, visible, UIRect2D(0, 0, 15, 16));
    CHECK(Equal(clippedLeft.pos.x, 110));
    CHECK(Equal(clippedLeft.pos.y, 55));
    CHECK(Equal(clippedLeft.size.width, 5));
    CHECK(Equal(clippedLeft.size.height, 11));

    const UIRect2D clippedRight = UIListCtrlClipRect(widget, visible, UIRect2D(35, 20, 40, 20));
    CHECK(Equal(clippedRight.pos.x, 135));
    CHECK(Equal(clippedRight.pos.y, 70));
    CHECK(Equal(clippedRight.size.width, 15));
    CHECK(Equal(clippedRight.size.height, 15));
}
