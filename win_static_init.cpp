// With GLib linked statically, its init runs from a .CRT$XCU constructor, but
// glibmm's constructors (earlier in the link order) call into GLib before then
// and crash on its uninitialised locks. .CRT$XCT runs ahead of .CRT$XCU.

extern "C" {
void g_clock_win32_init(void);
void g_thread_win32_init(void);
void glib_init(void);
}

namespace {

void initGlibEarly() {
    // The same steps, in the same order, as GLib's own constructor
    g_clock_win32_init();
    g_thread_win32_init();
    glib_init();
}

}

#pragma section(".CRT$XCT", read)
extern "C" __declspec(allocate(".CRT$XCT")) void (*const glibEarlyInit)() = initGlibEarly;
// The linker would otherwise drop it, as nothing refers to it
#pragma comment(linker, "/include:glibEarlyInit")
