// Linux-only manual UI smoke helper, intentionally excluded from CMake release.
// Sends synthetic X11 clicks to the FieldLite test window under Xvfb.
#include <X11/Xlib.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {

Window LocateWindow(Display* display, Window parent, int depth) {
    if (depth < 0) return None;
    char* title = nullptr;
    if (XFetchName(display, parent, &title) && title) {
        const bool found = std::strstr(title, "FieldLite") != nullptr;
        XFree(title);
        if (found) return parent;
    }
    Window root = None, p = None, *children = nullptr;
    unsigned int count = 0;
    if (!XQueryTree(display, parent, &root, &p, &children, &count)) return None;
    Window answer = None;
    for (unsigned int i = 0; i < count && answer == None; ++i)
        answer = LocateWindow(display, children[i], depth-1);
    if (children) XFree(children);
    return answer;
}

void Click(Display* display, Window window, int x, int y) {
    XWindowAttributes attrs{};
    if (!XGetWindowAttributes(display, window, &attrs)) return;
    XWarpPointer(display, None, window, 0, 0, 0, 0, x, y);
    XFlush(display);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    XEvent event{};
    event.xbutton.type = ButtonPress;
    event.xbutton.display = display;
    event.xbutton.window = window;
    event.xbutton.root = attrs.root;
    event.xbutton.subwindow = None;
    event.xbutton.time = CurrentTime;
    event.xbutton.x = x;
    event.xbutton.y = y;
    event.xbutton.same_screen = True;
    event.xbutton.button = Button1;
    event.xbutton.state = 0;
    XSendEvent(display, window, True, ButtonPressMask, &event);
    XFlush(display);
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    event.xbutton.type = ButtonRelease;
    XSendEvent(display, window, True, ButtonReleaseMask, &event);
    XFlush(display);
}

} // namespace

int main(int argc, char** argv) {
    Display* display = XOpenDisplay(nullptr);
    if (!display) return 2;
    Window window = None;
    for (int i = 0; i < 40 && window == None; ++i) {
        window = LocateWindow(display, DefaultRootWindow(display), 3);
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
    if (window == None) { XCloseDisplay(display); return 3; }
    std::printf("Found FieldLite X11 window: %lu\n", static_cast<unsigned long>(window));
    if (argc > 1 && (std::strcmp(argv[1], "deploy") == 0 ||
                     std::strcmp(argv[1], "deploy1080") == 0)) {
        Click(display, window, 380, 440); // title -> setup
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        Click(display, window, 770, 730); // setup -> loadout
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        Click(display, window, 1170, 855); // loadout -> play
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        if (std::strcmp(argv[1], "deploy1080") == 0) {
            XMoveResizeWindow(display, window, 0, 0, 1920, 1080);
            XFlush(display);
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
        }
    }
    XCloseDisplay(display);
    return 0;
}
