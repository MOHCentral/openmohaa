#pragma once

#include "uirect2d.h"

#include <cmath>

// Geometry is expressed in widget pixels.  Text positions are converted to
// font coordinates only at the drawing call.
constexpr float UI_LISTCTRL_PADDING = 2.0f;

inline int UIListCtrlRowHeight(int fontHeight, float scaleY)
{
    return static_cast<int>(fontHeight + 2.0f * UI_LISTCTRL_PADDING * scaleY + 0.5f);
}

inline int UIListCtrlFitPadding(int spare, int count, int padding)
{
    if (count <= 0) {
        return padding;
    }
    const int available = spare > 0 ? spare / count : 0;
    return available < padding ? available : padding;
}

inline UIRect2D UIListCtrlTextRect(const UIRect2D& cell, float scaleX)
{
    const float wanted = UI_LISTCTRL_PADDING * scaleX;
    const float available = cell.size.width > 1.0f ? (cell.size.width - 1.0f) * 0.5f : 0.0f;
    const float inset = wanted < available ? wanted : available;
    return UIRect2D(cell.pos.x + inset, cell.pos.y, cell.size.width - 2.0f * inset, cell.size.height);
}

inline float UIListCtrlTextY(const UIRect2D& cell, int fontHeight, float scaleY)
{
    return (cell.pos.y + (cell.size.height - fontHeight) * 0.5f) / scaleY;
}

template <typename HeightAt>
inline int UIListCtrlItemAtY(float y, float top, int firstItem, int itemCount, HeightAt heightAt)
{
    int item = firstItem;
    while (item < itemCount) {
        const int height = heightAt(item);
        if (y < top + height) {
            break;
        }
        top += height;
        item++;
    }
    return item;
}

inline UIRect2D UIListCtrlClipRect(
    const UIRect2D& screenFrame, const UIRect2D& visibleFrame, const UIRect2D& localRect
)
{
    const float left = std::fmax(screenFrame.pos.x + localRect.pos.x, visibleFrame.pos.x);
    const float top = std::fmax(screenFrame.pos.y + localRect.pos.y, visibleFrame.pos.y);
    const float right = std::fmin(screenFrame.pos.x + localRect.getMaxX(), visibleFrame.getMaxX());
    const float bottom = std::fmin(screenFrame.pos.y + localRect.getMaxY(), visibleFrame.getMaxY());

    return UIRect2D(
        left, top, std::fmax(0.0f, right - left), std::fmax(0.0f, bottom - top)
    );
}
