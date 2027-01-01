#pragma once

namespace bartender {
// Existing x,y entries imply the authored size. An optional third number
// stores the percentage. In memory zero means no adjustment.
struct Offset {
    int x, y;
    int zoom = 0;
    static constexpr int minimum = -50, maximum = 100, step = 5;
    double factor() const { return (100+zoom)/100.0; }
    static constexpr int bias = 4096;
    static bool valid(int n) { return n > -bias && n < bias; }
    bool operator==(Offset b) const { return x == b.x && y == b.y && zoom == b.zoom; }
    bool moved() const { return x != 0 || y != 0 || zoom != 0; }

    static bool parseNumber(const char*& p, int& n) {
        bool negative = *p == '-';
        if (negative) ++p;
        if (*p < '0' || *p > '9') return false;
        n = 0;
        do {
            n = n*10 + (*p++ - '0');
            if (!valid(n)) return false;
        } while (*p >= '0' && *p <= '9');
        if (negative) n = -n;
        return true;
    }
    static Offset parse(const char* p) {
        Offset value{};
        if (!parseNumber(p, value.x) || *p++ != ',' || !parseNumber(p, value.y)) return {};
        if (*p) {
            int percent;
            if (*p++ != ',' || !parseNumber(p,percent) || *p ||
                percent < 100+minimum || percent > 100+maximum) return {};
            value.zoom = percent-100;
        }
        return value;
    }
    static char* append(char* p, int n) {
        if (n < 0) { *p++ = '-'; n = -n; }
        for (int div = 1000; div; div /= 10)
            if (n >= div || div == 1) *p++ = char('0' + n/div % 10);
        return p;
    }
    void format(char (&text)[16]) const {
        char* p = append(text, x);
        *p++ = ',';
        p = append(p, y);
        if (zoom) {
            *p++ = ',';
            p = append(p,100+zoom);
        }
        *p = 0;
    }
};

}
