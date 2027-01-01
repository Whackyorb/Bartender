#pragma once
#include "input.h"

// F4SE 0.7.9 ScaleformMovie, ScaleformValue and ScaleformCallbacks.
// Values are scoped to one call on the movie thread.
namespace bartender::gfx {
struct Value;
struct Root { void** methods; };
struct View { Byte reserved[0x18]; Root* root; };
struct Scaleform {
    U32 version;
    bool (*registerPlugin)(const char*, bool (*)(View*, Value*));
};

struct DisplayInfo {
    double x, y, rotation, scaleX, scaleY, alpha;
    Byte unused[0xd4 - 0x30];
    uint16_t flags;
    Byte visible, reserved; // 1.11.240 stores visibility at 0xd6
};
static_assert(sizeof(DisplayInfo) == 0xd8 && offsetof(DisplayInfo, flags) == 0xd4);
inline void (*release)(void*, Value*, void*);
inline bool (*getDisplay)(void*, void*, DisplayInfo*);
inline bool (*setDisplay)(void*, void*, const DisplayInfo*);
inline bool (*pushBack)(void*,void*,Value*);
inline bool (*setMember)(void*,void*,const char*,const Value*,bool);
inline bool (*getMember)(void*, void*, const char*, Value*, bool);

struct Value {
    void* api = nullptr;
    U32 type = 0;
    union {
        void* object = nullptr;
        int32_t integer;
        double number;
        bool boolean;
    };
    void* extra = nullptr;
    Value() = default;
    explicit Value(double n) : type(5), number(n) {}
    explicit Value(bool b) : type(2), boolean(b) {}
    explicit Value(int n) : type(3), integer(n) {}
    Value(const Value&) = delete;
    Value& operator=(const Value&) = delete;
    ~Value() {
        if ((type & 0x40) && api) release(api, this, object);
    }
    bool is(U32 kind) const { return (type & 0x8f) == kind && object; }
    bool equals(const char* text) const {
        if (!is(6)) return false;
        const char* s = type & 0x40 ? *static_cast<const char* const*>(object) : static_cast<const char*>(object);
        if (!s) return false;
        while (*s && *s == *text) { ++s; ++text; }
        return *s == *text;
    }
    bool numeric(double& out) const {
        if (type == 3 || type == 4) out = integer;
        else if (type == 5) out = number;
        else return false;
        return out > -65536 && out < 65536;
    }
    bool put(const char* key, const Value& value) const {
        return setMember && api && (is(8) || is(10)) && setMember(api,object,key,&value,is(10));
    }
    bool append(Value& entry) const {
        return pushBack && api && is(9) && pushBack(api,object,&entry);
    }
    bool field(const char* name, double& out) const {
        Value value;
        return api && is(8) && getMember(api, object, name, &value, false) && value.numeric(out);
    }
};
struct Args {
    Value* result;
    View* movie;
    Value* self;
    void* reserved;
    Value* values;
    U32 count;
};
static_assert(offsetof(DisplayInfo, visible) == 0xd6);
struct Listener;
struct Dispatch {
    void (*destroy)(Listener*, U32);
    void (*invoke)(Listener*, Args*);
};
struct Listener {
    const Dispatch* methods;
    int32_t references;
    Screen screen;
};
static_assert(sizeof(Value) == 0x20 && offsetof(Value, object) == 0x10);
static_assert(offsetof(View, root) == 0x18 && offsetof(Args, values) == 0x20);
static_assert(offsetof(Listener, references) == 8);

struct Movie {
    Root* root;
    template<class T> T method(int index) const {
        return reinterpret_cast<T>(root->methods[index]);
    }
    bool ready() const {
        if (!root || !root->methods) return false;
        constexpr int used[] = {0x2c, 0x2e, 0x30, 0x31, 0x32, 0x39};
        for (int i : used) if (!root->methods[i]) return false;
        return true;
    }
    bool get(const char* path, Value& v) const {
        return method<bool (*)(Root*, Value*, const char*)>(0x32)(root, &v, path);
    }
    bool clip(const char* path) const {
        Value v;
        return get(path,v) && v.is(10);
    }
    bool flag(const char* path) const {
        Value v;
        return get(path,v) && v.type == 2 && v.boolean;
    }
    bool set(const char* path, const Value& value) const {
        using Set = bool (*)(Root*, const char*, const Value*, U32);
        return method<Set>(0x31)(root, path, &value, 0);
    }
    bool string(Value& v, const char* text) const {
        method<void (*)(Root*, Value*, const char*)>(0x2c)(root, &v, text);
        return v.is(6);
    }
    bool text(const char* path, const char* s) const {
        Value v;
        return string(v, s) && set(path, v);
    }
    bool construct(Value& v, const char* name, const Value* args = nullptr, U32 n = 0) const {
        using Create = void (*)(Root*, Value*, const char*, const Value*, U32);
        method<Create>(0x2e)(root, &v, name, args, n);
        return v.is(8) || v.is(10);
    }
    // GFx has a dedicated array factory. Passing "Array" as a class name
    // and invoking push through a movie path is unreliable in Scaleform.
    bool array(Value& v) const {
        auto make = method<void (*)(Root*,Value*)>(0x2f);
        if (!make) return false;
        make(root,&v);
        return v.is(9);
    }
    bool create(Value& v, const char* name) const {
        return construct(v,name) && v.is(10);
    }
    bool invoke(const char* path, Value& result, const Value* args, U32 n) const {
        using Invoke = bool (*)(Root*, const char*, Value*, const Value*, U32);
        return method<Invoke>(0x39)(root, path, &result, args, n);
    }
    bool call(const char* path, const Value* args = nullptr, U32 n = 0) const {
        Value result;
        return invoke(path, result, args, n);
    }
    // Tint a single field when its siblings need to stay white.
    bool tint(double red, double green, double blue, const char* path="root.transform.colorTransform") const {
        if (!(red >= 0 && red <= 1 && green >= 0 && green <= 1 && blue >= 0 && blue <= 1)) return false;
        Value transform;
        return get(path,transform) && transform.is(8) &&
               set("root.btTint",transform) &&
               set("root.btTint.redMultiplier",Value(red)) &&
               set("root.btTint.greenMultiplier",Value(green)) &&
               set("root.btTint.blueMultiplier",Value(blue)) &&
               set(path,transform);
    }
    bool function(Value& result, Listener* listener) const {
        method<void (*)(Root*, Value*, Listener*, void*)>(0x30)(root,&result,listener,nullptr);
        return result.object != nullptr;
    }
    bool listen(Listener* listener) const {
        // Run after the menu has populated this frame's controls.
        Value args[4] = {{}, {}, Value(false), Value(-100)};
        if (!string(args[0],"enterFrame")) return false;
        // Flash broadcasts enterFrame to each object separately. Priority only
        // orders callbacks on the same object as the menu's layout handlers.
        const char* target = listener->screen == Screen::dialogue ?
            "root.Menu_mc.addEventListener" : "root.addEventListener";
        return function(args[1],listener) && call(target,args,4);
    }
    bool display(const char* path, Value& clip, DisplayInfo& info) const {
        return get(path,clip) && clip.is(10) && clip.api && getDisplay(clip.api,clip.object,&info)
            && info.x > -32768 && info.x < 32768 && info.y > -32768 && info.y < 32768;
    }
    // SetDisplayInfo requires a successful read on the same value. Use
    // only the fields we own so timeline fades and rotations can continue.
    static bool transform(const Value& clip, const DisplayInfo& info,
                          double x, double y, double sx, double sy) {
        DisplayInfo delta{};
        if (x != info.x || y != info.y) {
            delta.x = x;
            delta.y = y;
            delta.flags |= 3;
        }
        if (sx-info.scaleX > .001 || info.scaleX-sx > .001 ||
            sy-info.scaleY > .001 || info.scaleY-sy > .001) {
            delta.scaleX = sx;
            delta.scaleY = sy;
            delta.flags |= 24;
        }
        return !delta.flags || setDisplay(clip.api,clip.object,&delta);
    }
    static bool visibility(const Value& clip, bool visible) {
        DisplayInfo delta{};
        delta.visible = visible;
        delta.flags = 64;
        return setDisplay(clip.api,clip.object,&delta);
    }
};
}
