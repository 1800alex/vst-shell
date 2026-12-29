#pragma once
// What the tests need from an X11 desktop: pictures of the screen, real mouse clicks and keys. In a file of its own because
// X11's headers define words like None, Bool and Success as macros.
#include <cstdint>
#include <vector>

namespace x11
{
struct Area { int x = 0, y = 0, w = 0, h = 0; };

/** Where a window's content is on the screen. */
Area areaOf (unsigned long window);
/** The whole screen. */
Area screen();
/** The pixels of a part of the screen (0xffRRGGBB, row by row), empty if that isn't possible. `area` is cut to the screen. */
std::vector<uint32_t> grab (Area& area);
/** Windows directly on the desktop that are visible: menus are windows of their own. */
int visibleWindows();
void moveMouse (int x, int y);
void mouseButton (bool down);
/** By the name X11 has for it: that of a letter is its small form in ASCII. */
void key (unsigned long name, bool down);
constexpr unsigned long shiftKey = 0xffe1, controlKey = 0xffe3;
} // namespace x11
