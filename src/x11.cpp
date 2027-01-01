#include "x11.h"
#include <QSocketNotifier>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <xcb/xcb.h>
#include <xcb/xtest.h>

struct Free { void operator()(void *p) const { std::free(p); } };
template <class T> static std::unique_ptr<T, Free> own(T *p) { return std::unique_ptr<T, Free>(p); }

X11::X11(QObject *parent) : QObject(parent) {
    int screen = 0;
    conn_ = xcb_connect(nullptr, &screen);
    if (xcb_connection_has_error(conn_)) {
        xcb_disconnect(conn_);
        conn_ = nullptr;
        return;
    }
    auto it = xcb_setup_roots_iterator(xcb_get_setup(conn_));
    while (screen-- > 0) xcb_screen_next(&it);
    root_ = it.data->root;
    auto *n = new QSocketNotifier(xcb_get_file_descriptor(conn_), QSocketNotifier::Read, this);
    connect(n, &QSocketNotifier::activated, this, [this, n] {
        readEvents();
        if (xcb_connection_has_error(conn_)) n->setEnabled(false);
    });
}

X11::~X11() {
    if (conn_) xcb_disconnect(conn_);
}

static xcb_atom_t atom(xcb_connection_t *c, const char *name) {
    auto r = own(xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, quint16(std::strlen(name)), name), nullptr));
    return r ? r->atom : xcb_atom_t(XCB_ATOM_NONE);
}

static QList<quint32> prop(xcb_connection_t *c, xcb_window_t w, xcb_atom_t a) {
    auto r = own(xcb_get_property_reply(c, xcb_get_property(c, 0, w, a, XCB_ATOM_ANY, 0, 4096), nullptr));
    if (!r || r->format != 32) return {};
    auto *v = static_cast<quint32 *>(xcb_get_property_value(r.get()));
    return QList<quint32>(v, v + xcb_get_property_value_length(r.get()) / 4);
}

QList<QRect> X11::windows() const {
    QList<QRect> out;
    if (!conn_) return out;
    QList<quint32> ids = prop(conn_, root_, atom(conn_, "_NET_CLIENT_LIST_STACKING"));
    if (ids.isEmpty()) { // no EWMH window manager
        if (auto t = own(xcb_query_tree_reply(conn_, xcb_query_tree(conn_, root_), nullptr))) {
            auto *k = xcb_query_tree_children(t.get());
            ids = QList<quint32>(k, k + xcb_query_tree_children_length(t.get()));
        }
    }
    const auto frameAtom = atom(conn_, "_NET_FRAME_EXTENTS"), gtkAtom = atom(conn_, "_GTK_FRAME_EXTENTS");
    for (auto it = ids.crbegin(); it != ids.crend(); ++it) {
        auto attr = own(xcb_get_window_attributes_reply(conn_, xcb_get_window_attributes(conn_, *it), nullptr));
        if (!attr || attr->map_state != XCB_MAP_STATE_VIEWABLE || attr->_class == XCB_WINDOW_CLASS_INPUT_ONLY) continue;
        auto geo = own(xcb_get_geometry_reply(conn_, xcb_get_geometry(conn_, *it), nullptr));
        auto pos = own(xcb_translate_coordinates_reply(conn_, xcb_translate_coordinates(conn_, *it, root_, 0, 0), nullptr));
        if (!geo || !pos) continue;
        QRect r(pos->dst_x, pos->dst_y, geo->width, geo->height);
        if (auto e = prop(conn_, *it, gtkAtom); e.size() == 4) // client-side shadow is not window content
            r.adjust(int(e[0]), int(e[2]), -int(e[1]), -int(e[3]));
        else if (auto f = prop(conn_, *it, frameAtom); f.size() == 4)
            r.adjust(-int(f[0]), -int(f[2]), int(f[1]), int(f[3]));
        if (r.width() > 8 && r.height() > 8) out << r;
    }
    return out;
}

void X11::scrollDown(const QPoint &p, int notches) {
    if (!conn_) return;
    xcb_warp_pointer(conn_, XCB_NONE, root_, 0, 0, 0, 0, qint16(p.x()), qint16(p.y()));
    for (int i = 0; i < notches; ++i) {
        xcb_test_fake_input(conn_, XCB_BUTTON_PRESS, 5, XCB_CURRENT_TIME, root_, 0, 0, 0);
        xcb_test_fake_input(conn_, XCB_BUTTON_RELEASE, 5, XCB_CURRENT_TIME, root_, 0, 0, 0);
    }
    xcb_flush(conn_);
}

static quint32 keysym(int key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return quint32(key - Qt::Key_A + 'a');
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35) return quint32(0xffbe + key - Qt::Key_F1);
    if (key >= 0xc0 && key <= 0xde && key != 0xd7) return quint32(key + 0x20); // umlauts and accents
    if (key >= 0x20 && key <= 0xff) return quint32(key);
    switch (key) {
    case Qt::Key_Print: case Qt::Key_SysReq: return 0xff61;
    case Qt::Key_Pause: return 0xff13;
    case Qt::Key_ScrollLock: return 0xff14;
    case Qt::Key_Insert: return 0xff63;
    case Qt::Key_Home: return 0xff50;
    case Qt::Key_End: return 0xff57;
    case Qt::Key_PageUp: return 0xff55;
    case Qt::Key_PageDown: return 0xff56;
    case Qt::Key_Left: return 0xff51;
    case Qt::Key_Up: return 0xff52;
    case Qt::Key_Right: return 0xff53;
    case Qt::Key_Down: return 0xff54;
    case Qt::Key_Tab: case Qt::Key_Backtab: return 0xff09;
    case Qt::Key_Backspace: return 0xff08;
    case Qt::Key_Return: return 0xff0d;
    case Qt::Key_Enter: return 0xff8d;
    case Qt::Key_Escape: return 0xff1b;
    case Qt::Key_Delete: return 0xffff;
    case Qt::Key_Menu: return 0xff67;
    case Qt::Key_VolumeDown: return 0x1008ff11;
    case Qt::Key_VolumeMute: return 0x1008ff12;
    case Qt::Key_VolumeUp: return 0x1008ff13;
    case Qt::Key_MediaPlay: case Qt::Key_MediaTogglePlayPause: return 0x1008ff14;
    case Qt::Key_MediaStop: return 0x1008ff15;
    case Qt::Key_MediaPrevious: return 0x1008ff16;
    case Qt::Key_MediaNext: return 0x1008ff17;
    default: return 0;
    }
}

// Caps Lock and Num Lock must not prevent a hotkey from firing.
static constexpr quint16 kLocks[] = {0, XCB_MOD_MASK_LOCK, XCB_MOD_MASK_2, XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2};

void X11::ungrab() {
    for (const auto &g : std::as_const(grabs_))
        for (auto l : kLocks) xcb_ungrab_key(conn_, g.code, root_, g.mods | l);
    grabs_.clear();
    xcb_flush(conn_);
}

QStringList X11::setHotkeys(const QMap<QString, QKeySequence> &keys) {
    if (!conn_) return keys.keys();
    ungrab();
    const auto *setup = xcb_get_setup(conn_);
    const int first = setup->min_keycode, count = setup->max_keycode - first + 1;
    auto map = own(xcb_get_keyboard_mapping_reply(
        conn_, xcb_get_keyboard_mapping(conn_, quint8(first), quint8(count)), nullptr));
    QStringList failed;
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        if (it.value().isEmpty()) continue;
        const QKeyCombination combo = it.value()[0];
        const quint32 sym = keysym(combo.key());
        quint8 code = 0;
        if (map && sym) {
            const auto *syms = xcb_get_keyboard_mapping_keysyms(map.get());
            // Column 1 holds the shifted symbols: Shift+1 arrives from Qt as "Shift+!".
            for (int col = 0; col < qMin(2, int(map->keysyms_per_keycode)) && !code; ++col)
                for (int i = 0; i < count && !code; ++i)
                    if (syms[i * map->keysyms_per_keycode + col] == sym) code = quint8(first + i);
        }
        if (!code) {
            failed << it.key();
            continue;
        }
        quint16 mods = 0;
        const auto m = combo.keyboardModifiers();
        if (m & Qt::ShiftModifier) mods |= XCB_MOD_MASK_SHIFT;
        if (m & Qt::ControlModifier) mods |= XCB_MOD_MASK_CONTROL;
        if (m & Qt::AltModifier) mods |= XCB_MOD_MASK_1;
        if (m & Qt::MetaModifier) mods |= XCB_MOD_MASK_4;
        bool ok = true;
        for (auto l : kLocks) {
            auto cookie = xcb_grab_key_checked(conn_, 1, root_, mods | l, code, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
            if (own(xcb_request_check(conn_, cookie))) ok = false;
        }
        grabs_ << Grab{code, mods, it.key()};
        if (!ok) failed << it.key();
    }
    return failed;
}

void X11::readEvents() {
    constexpr quint16 relevant = XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1 | XCB_MOD_MASK_4;
    QStringList fired; // emit afterwards, a handler may change the grabs
    while (auto ev = own(xcb_poll_for_event(conn_))) {
        if ((ev->response_type & 0x7f) != XCB_KEY_PRESS) continue;
        auto *k = reinterpret_cast<xcb_key_press_event_t *>(ev.get());
        for (const auto &g : std::as_const(grabs_))
            if (g.code == k->detail && g.mods == (k->state & relevant)) fired << g.id;
    }
    for (const auto &id : std::as_const(fired)) Q_EMIT hotkey(id);
}
