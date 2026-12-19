// Replacements for the libc calls that load shared libraries at runtime, which
// crashes a statically linked binary. Hooked in with the linker's --wrap option.

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <grp.h>
#include <pwd.h>
#include <sys/types.h>

namespace {

// Looks up an entry by reading /etc directly, bypassing NSS
template <typename Entry, typename Read, typename Match>
int findEntry(const char* path, Read read, Match match, Entry* entry,
              char* buffer, size_t size, Entry** result) {
    *result = nullptr;

    FILE* file = fopen(path, "re");
    if (!file) return errno;

    Entry* found = nullptr;
    int error;
    while ((error = read(file, entry, buffer, size, &found)) == 0) {
        if (match(*found)) {
            *result = found;
            break;
        }
    }

    fclose(file);

    // ENOENT is the end of the file: no such entry, which is not an error
    return error == ENOENT ? 0 : error;
}

}

extern "C" {

// ALSA plugins (PulseAudio, PipeWire) would bring a second libc into the process
void* __wrap_dlopen(const char*, int) {
    return nullptr;
}

int __wrap_dlinfo(void*, int, void*) {
    return -1;
}

int __wrap_getgrnam_r(const char* name, group* entry, char* buffer, size_t size, group** result) {
    return findEntry("/etc/group", fgetgrent_r,
                     [name](const group& g) { return strcmp(g.gr_name, name) == 0; },
                     entry, buffer, size, result);
}

int __wrap_getpwnam_r(const char* name, passwd* entry, char* buffer, size_t size, passwd** result) {
    return findEntry("/etc/passwd", fgetpwent_r,
                     [name](const passwd& p) { return strcmp(p.pw_name, name) == 0; },
                     entry, buffer, size, result);
}

int __wrap_getpwuid_r(uid_t uid, passwd* entry, char* buffer, size_t size, passwd** result) {
    return findEntry("/etc/passwd", fgetpwent_r,
                     [uid](const passwd& p) { return p.pw_uid == uid; },
                     entry, buffer, size, result);
}

passwd* __wrap_getpwuid(uid_t uid) {
    static passwd entry;
    static char buffer[4096];
    passwd* result;

    __wrap_getpwuid_r(uid, &entry, buffer, sizeof(buffer), &result);

    return result;
}

}
