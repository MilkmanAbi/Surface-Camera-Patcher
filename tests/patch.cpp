// Runs the app's own patch code. No arguments: made-up files. With arguments: real plug-ins, "in.dll out.dll" pairs.
#include "../src/core.cpp"
#include <stdio.h>
static int bad = 0; static void check(bool ok, const char* what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static std::vector<BYTE> make(const Spot& s, size_t at) { std::vector<BYTE> b(4096, 0x1f); memcpy(&b[at], s.before, 16); memcpy(&b[at + 16], s.stock, 8); memcpy(&b[at + 24], s.after, 8); return b; }
// what the two new instructions put in the register
static unsigned value(const BYTE* f) { unsigned a, b; memcpy(&a, f, 4); memcpy(&b, f + 4, 4); return (a >> 5 & 0xffff) | (b >> 5 & 0xffff) << 16; }
int wmain(int c, wchar_t** v) {
    for (auto& s : kSpots) {
        size_t at = 0; const Spot* w = nullptr; auto b = make(s, 1024); unsigned mul, shift, set, zero; memcpy(&mul, s.stock, 4); memcpy(&shift, s.stock + 4, 4); memcpy(&set, s.fixed, 4); memcpy(&zero, s.after, 4);
        check(inspect(b, &at, &w) == 1 && at == 1040 && w == &s, "stock is recognised"); check(value(s.fixed) == 1920 * 1080 * 10 / 8, "new size is 2592000"); check((shift & 31) == (set & 31) && (shift & 31) == (zero & 31), "same register as the original");
        memcpy(&b[at], w->fixed, 8); check(inspect(b) == 2, "patched is recognised"); b[at] ^= 1; check(inspect(b) == 0, "anything else is refused");
        auto two = make(s, 1024), more = make(s, 2048); memcpy(&two[2048], &more[2048], 32); check(inspect(two) == 0, "two matches are refused");
    }
    auto mix = make(kSpots[0], 1024); memcpy(&mix[1048], kSpots[1].after, 8); check(inspect(mix) == 0, "a mix of both laptops is refused"); check(inspect({}) == 0 && inspect(std::vector<BYTE>(31)) == 0, "empty and tiny files are refused");
    for (int i = 1; i + 1 < c; i += 2) {
        std::vector<BYTE> b; size_t at = 0; const Spot* s = nullptr; if (!readAll(v[i], b) || inspect(b, &at, &s) != 1) { printf("FAIL  %ls not recognised\n", v[i]); bad++; continue; }
        memcpy(&b[at], s->fixed, 8); check(inspect(b) == 2, "real file patched"); printf("      at file offset 0x%zx, model %d\n", at, (int)(s - kSpots)); FILE* f; if (!_wfopen_s(&f, v[i + 1], L"wb")) { fwrite(b.data(), 1, b.size(), f); fclose(f); }
    }
    printf("%d failed\n", bad); return bad != 0;
}
