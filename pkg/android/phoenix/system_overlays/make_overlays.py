#!/usr/bin/env python3
"""Writes this build's system overlays, which the built-in gamepads are
made from (input_overlay_builtin_systems in input_overlay_layout.c). The
Nintendo DS and 3DS ones have the layouts of those in common-overlays
(gamepads/Named_Overlays); the others are laid out as Default is, their
buttons and what they send after the common-overlays ones (CC BY 4.0) and
the cores' own mappings. All are drawn as the neo-retropad buttons are, so
that they look like the rest and are laid out with the touch layout
editor like them. Usage: make_overlays.py <out dir>"""
import sys

NEO = "../neo-retropad/img/default/"
OWN = "../neo-custom/img/"

LANDSCAPE = 1.77777778
PORTRAIT = 0.56236559


def desc(lines, page, i, spec, image=None, **extra):
    lines.append('overlay%d_desc%d = "%s"' % (page, i, spec))
    if image:
        lines.append('overlay%d_desc%d_overlay = "%s"' % (page, i, image))
    for k, v in extra.items():
        lines.append("overlay%d_desc%d_%s = %s" % (page, i, k, v))


def spec(action, x, y, shape, w, h):
    return "%s,%.5f,%.5f,%s,%.5f,%.5f" % (action, x, y, shape, w, h)


def cluster(landscape):
    """The neo-retropad D-pad or face buttons, as offsets from their
    middle, in the units of a landscape or portrait page"""
    if landscape:
        dpad = [  # action, dx, dy, w, h, image
            ("down", 0, 0.08700, 0.03441, 0.07553, "dpad_down"),
            ("left", -0.04893, 0, 0.04247, 0.06119, "dpad_left"),
            ("right", 0.04892, 0, 0.04247, 0.06119, "dpad_right"),
            ("up", 0, -0.08700, 0.03441, 0.07553, "dpad_up"),
            ("down", 0, 0.12476, 0.03441, 0.03776, None),
            ("left", -0.07016, 0, 0.02124, 0.06119, None),
            ("right", 0.07016, 0, 0.02124, 0.06119, None),
            ("up", 0, -0.12476, 0.03441, 0.03776, None),
            ("down|left", -0.06720, 0.11950, 0.02419, 0.04302, None),
            ("down|right", 0.06720, 0.11950, 0.02419, 0.04302, None),
            ("up|left", -0.06720, -0.11950, 0.02419, 0.04302, None),
            ("up|right", 0.06720, -0.11950, 0.02419, 0.04302, None)]
        area = (0.089583, 0.159259)
        face = [("a", 0.05699, 0), ("b", 0, 0.10134),
                ("x", 0, -0.10134), ("y", -0.05699, 0)]
        face_size = (0.03441, 0.06119)
        combos = [("x|y", -0.03638, -0.06398), ("x|y", -0.02388, -0.04175),
                  ("a|b", 0.02612, 0.04713), ("a|b", 0.03862, 0.06936),
                  ("y|b", -0.03638, 0.06936), ("y|b", -0.02388, 0.04713),
                  ("x|a", 0.02612, -0.04175), ("x|a", 0.03862, -0.06398)]
        combo_size = (0.01389, 0.02469)
    else:
        dpad = [
            ("down", 0, 0.04892, 0.06119, 0.04247, "dpad_down"),
            ("left", -0.08700, 0, 0.07553, 0.03441, "dpad_left"),
            ("right", 0.08700, 0, 0.07553, 0.03441, "dpad_right"),
            ("up", 0, -0.04892, 0.06119, 0.04247, "dpad_up"),
            ("down", 0, 0.07016, 0.06119, 0.02124, None),
            ("left", -0.12476, 0, 0.03776, 0.03441, None),
            ("right", 0.12476, 0, 0.03776, 0.03441, None),
            ("up", 0, -0.07016, 0.06119, 0.02124, None),
            ("down|left", -0.11950, 0.06720, 0.04302, 0.02419, None),
            ("down|right", 0.11950, 0.06720, 0.04302, 0.02419, None),
            ("up|left", -0.11950, -0.06720, 0.04302, 0.02419, None),
            ("up|right", 0.11950, -0.06720, 0.04302, 0.02419, None)]
        area = (0.159259, 0.089583)
        face = [("a", 0.10134, 0), ("b", 0, 0.05699),
                ("x", 0, -0.05699), ("y", -0.10134, 0)]
        face_size = (0.06119, 0.03441)
        combos = [("x|y", -0.06460, -0.03768), ("x|y", -0.03935, -0.01998),
                  ("a|b", 0.04297, 0.02355), ("a|b", 0.06312, 0.04124),
                  ("y|b", -0.06120, 0.03671), ("y|b", -0.04105, 0.02355),
                  ("x|a", 0.04467, -0.02338), ("x|a", 0.06397, -0.03768)]
        combo_size = (0.02469, 0.01389)
    return dpad, area, face, face_size, combos, combo_size


def pad(lines, page, n, dpad_at, face_at, landscape):
    dpad, area, face, face_size, combos, combo_size = cluster(landscape)
    cx, cy = dpad_at
    desc(lines, page, n, spec("dpad_area", cx, cy, "radial", *area),
         reach_x=1.9, reach_y=1.6, range_mod=1.1, range_mod_exclusive="true")
    n += 1
    for action, dx, dy, w, h, image in dpad:
        desc(lines, page, n, spec(action, cx + dx, cy + dy, "rect", w, h),
             NEO + image + ".png" if image else None, reach_x=0)
        n += 1
    cx, cy = face_at
    desc(lines, page, n, spec("abxy_area", cx, cy, "rect", *area),
         reach_x=1.4, reach_y=1.4, range_mod=1.1, range_mod_exclusive="true")
    n += 1
    for action, dx, dy in face:
        desc(lines, page, n, spec(action, cx + dx, cy + dy, "rect",
             *face_size), NEO + "button_" + action + ".png", reach_x=0)
        n += 1
    for action, dx, dy in combos:
        desc(lines, page, n, spec(action, cx + dx, cy + dy, "radial",
             *combo_size), reach_x=0)
        n += 1
    return n


def page_header(lines, page, name, aspect, y_separation):
    lines += ["overlay%d_name = \"%s\"" % (page, name),
              "overlay%d_full_screen = true" % page,
              "overlay%d_normalized = true" % page,
              "overlay%d_aspect_ratio = %s" % (page, aspect),
              "overlay%d_block_x_separation = false" % page,
              "overlay%d_block_y_separation = %s" % (page, y_separation),
              "overlay%d_range_mod = 1.5" % page,
              "overlay%d_alpha_mod = 2.0" % page, ""]


def extras(lines, page, y, xs, hot):
    n = 0
    for (action, image, shape), x in zip(
            (("save_state", "savestate", "radial"),
             ("load_state", "loadstate", "radial"),
             ("turbo_enable", "turbo", "rect"),
             ("hold_enable", "hold", "radial"),
             ("osk_toggle", "osk", "rect")), xs):
        desc(lines, page, n, spec(action, x, y, shape, *hot), NEO + image + ".png")
        n += 1
    return n


def stick(lines, page, n, action, x, y, bg, knob, knob_image):
    """A neo-retropad analog stick: its ring, and the knob that moves,
    labelled C when it is the C-stick (for when buttons are drawn)"""
    desc(lines, page, n, spec(action, x, y, "radial", *bg),
         NEO + "analog_bg.png", saturate_pct=1000000.0, reach_x=0)
    extra = dict(movable="true", reach_x=1.3, reach_y=1.3,
                 range_mod=3.0, range_mod_exclusive="true")
    if knob_image.endswith("_c.png"):
        extra["label"] = '"C"'
    desc(lines, page, n + 1, spec(action, x, y, "radial", *knob),
         knob_image, **extra)
    return n + 2


def build(out, title, landscape, portrait):
    """@landscape and @portrait: the middle of the D-pad and of the face
    buttons, then the rest as (action, x, y, shape, size, image, extra)
    or (stick, action, x, y, ring size, knob size, knob image), and
    (rotate,) for the page turned to on rotating"""
    head = ["# %s, laid out as the common-overlays %s overlay, with" % (
        title, title),
            "# the neo-retropad buttons. Made by make_overlays.py.",
            "overlays = 5", ""]
    pages = []

    for page, name, aspect, ysep, other, layout in (
            (0, "landscape", LANDSCAPE, "false", "portrait", landscape),
            (1, "portrait", PORTRAIT, "true", "landscape", portrait)):
        l = []
        page_header(head, page, name, aspect, ysep)
        n = pad(l, page, 0, layout[0], layout[1], page == 0)
        for c in layout[2]:
            if c[0] == "stick":
                n = stick(l, page, n, *c[1:])
                continue
            if c[0] == "rotate":
                # Turned to on rotating
                desc(l, page, n, spec("overlay_next", 2.5, 2.5, "radial",
                     0.1, 0.1), next_target='"%s"' % other)
                n += 1
                continue
            action, x, y, shape, size, image, ex = c
            desc(l, page, n, spec(action, x, y, shape, *size), image, **ex)
            n += 1
        pages.append(["", "## Overlay %d: %s" % (page, name),
                      "overlay%d_descs = %d" % (page, n)] + l)

    l = []
    page_header(head, 2, "hidden", LANDSCAPE, "false")
    desc(l, 2, 0, spec("overlay_next", 0.80000, 0.08889, "radial",
         0.02150, 0.03824), NEO + "hotkey_show.png",
         next_target='"landscape"', reach_x=1.6, reach_y=1.6)
    pages.append(["", "## Overlay 2: hidden", "overlay2_descs = 1"] + l)

    # Never shown: controls the touch layout editor can add
    l = []
    page_header(head, 3, "landscape-extras", LANDSCAPE, "false")
    n = extras(l, 3, 0.95, (0.30, 0.40, 0.50, 0.60, 0.70), (0.02150, 0.03824))
    pages.append(["", "## Overlay 3: landscape-extras, to add from",
                  "overlay3_descs = %d" % n] + l)
    l = []
    page_header(head, 4, "portrait-extras", PORTRAIT, "true")
    n = extras(l, 4, 0.70, (0.175, 0.275, 0.375, 0.475, 0.575),
               (0.02850, 0.01600))
    pages.append(["", "## Overlay 4: portrait-extras, to add from",
                  "overlay4_descs = %d" % n] + l)

    with open(out, "w") as f:
        f.write("\n".join(head + sum(pages, [])) + "\n")


# Sizes on a landscape page, and on a portrait one
L_HOT, L_BIG, L_LR = (0.02150, 0.03824), (0.03011, 0.03824), (0.03011, 0.04589)
P_HOT, P_BIG, P_LR = (0.03824, 0.02151), (0.05354, 0.02151), (0.05354, 0.02581)
HOT = dict(reach_x=1.6, reach_y=1.6)
HOT_X = dict(reach_x=1.6, reach_y=1.6, exclusive="true")
L_SHOULDER = dict(reach_x=1.2, reach_y=1.6, exclusive="true")
P_SHOULDER = dict(reach_x=1.2, reach_y=2.0, exclusive="true")
P_SHOULDER2 = dict(reach_x=1.6, reach_y=2.0, exclusive="true")
L_MIDDLE = dict(reach_x=1.5, reach_y=1.6, exclusive="true")
P_MIDDLE = dict(reach_x=1.4, reach_y=1.4, exclusive="true")


def hide(x, y):
    return ("overlay_next", x, y, "radial", L_HOT, NEO + "hotkey_hide.png",
            dict(next_target='"hidden"', reach_x=1.6, reach_y=1.6))


def ds(out):
    build(out, "Nintendo DS", (
        (0.12500, 0.77778), (0.85938, 0.75000), (
            ("start", 0.93750, 0.28889, "rect", L_BIG, NEO + "button_start.png", L_MIDDLE),
            ("select", 0.06250, 0.28889, "rect", L_BIG, NEO + "button_select.png", L_MIDDLE),
            ("l", 0.03011, 0.50556, "rect", L_LR, OWN + "button_l.png", dict(L_SHOULDER, label='"L"')),
            ("r", 0.96989, 0.50556, "rect", L_LR, OWN + "button_r.png", dict(L_SHOULDER, label='"R"')),
            ("menu_toggle", 0.93750, 0.08889, "radial", L_HOT, NEO + "hotkey_menu.png", HOT),
            ("rotate",),
            hide(0.80000, 0.08889),
            ("r2|r3", 0.06250, 0.08889, "radial", L_HOT, OWN + "hotkey_swap_screens.png", HOT),
            ("toggle_fast_forward", 0.20000, 0.08889, "radial", L_HOT, NEO + "hotkey_fast_forward.png", HOT))), (
        (0.21606, 0.90440), (0.78393, 0.90440), (
            ("select", 0.5, 0.895, "rect", P_BIG, NEO + "button_select.png", P_MIDDLE),
            ("start", 0.5, 0.96, "rect", P_BIG, NEO + "button_start.png", P_MIDDLE),
            ("l", 0.1, 0.77, "rect", P_LR, OWN + "button_l.png", dict(P_SHOULDER, label='"L"')),
            ("r", 0.9, 0.77, "rect", P_LR, OWN + "button_r.png", dict(P_SHOULDER, label='"R"')),
            ("menu_toggle", 0.5, 0.77, "radial", P_HOT, NEO + "hotkey_menu.png", HOT_X),
            ("rotate",),
            ("r2|r3", 0.37, 0.77, "radial", P_HOT, OWN + "hotkey_swap_screens.png", HOT_X),
            ("toggle_fast_forward", 0.63, 0.77, "radial", P_HOT, NEO + "hotkey_fast_forward.png", HOT_X))))


def n3ds(out):
    build(out, "Nintendo 3DS", (
        (0.12500, 0.77778), (0.85938, 0.75000), (
            ("start", 0.4, 0.93, "rect", L_BIG, NEO + "button_start.png", L_MIDDLE),
            ("select", 0.6, 0.93, "rect", L_BIG, NEO + "button_select.png", L_MIDDLE),
            ("l", 0.03011, 0.08889, "rect", L_LR, OWN + "button_l.png", dict(L_SHOULDER, label='"L"')),
            ("l2", 0.12917, 0.08889, "rect", L_LR, OWN + "button_zl.png", dict(L_SHOULDER, label='"ZL"')),
            ("r", 0.96989, 0.08889, "rect", L_LR, OWN + "button_r.png", dict(L_SHOULDER, label='"R"')),
            ("r2", 0.87083, 0.08889, "rect", L_LR, OWN + "button_zr.png", dict(L_SHOULDER, label='"ZR"')),
            ("menu_toggle", 0.5, 0.93, "radial", L_HOT, NEO + "hotkey_menu.png", HOT),
            hide(0.80000, 0.08889),
            ("toggle_fast_forward", 0.20000, 0.08889, "radial", L_HOT, NEO + "hotkey_fast_forward.png", HOT),
            ("stick", "analog_left", 0.095, 0.35, (0.08710, 0.15488),
             (0.05054, 0.08987), NEO + "analog_stick.png"),
            ("stick", "analog_right", 0.93, 0.35, (0.06406, 0.11388),
             (0.03772, 0.06667), OWN + "analog_stick_c.png"),
            ("rotate",))), (
        (0.21606, 0.90440), (0.78393, 0.90440), (
            ("select", 0.5, 0.895, "rect", P_BIG, NEO + "button_select.png", P_MIDDLE),
            ("start", 0.5, 0.96, "rect", P_BIG, NEO + "button_start.png", P_MIDDLE),
            ("l", 0.1, 0.77, "rect", P_LR, OWN + "button_l.png", dict(P_SHOULDER, label='"L"')),
            ("l2", 0.25, 0.77, "rect", P_LR, OWN + "button_zl.png", dict(P_SHOULDER2, label='"ZL"')),
            ("r", 0.9, 0.77, "rect", P_LR, OWN + "button_r.png", dict(P_SHOULDER, label='"R"')),
            ("r2", 0.75, 0.77, "rect", P_LR, OWN + "button_zr.png", dict(P_SHOULDER2, label='"ZR"')),
            ("toggle_fast_forward", 0.5, 0.83, "radial", P_HOT, NEO + "hotkey_fast_forward.png", HOT_X),
            ("menu_toggle", 0.5, 0.77, "radial", P_HOT, NEO + "hotkey_menu.png", HOT_X),
            ("stick", "analog_left", 0.15, 0.625, (0.15488, 0.08710),
             (0.08987, 0.05054), NEO + "analog_stick.png"),
            ("stick", "analog_right", 0.88, 0.625, (0.11388, 0.06406),
             (0.06667, 0.03772), OWN + "analog_stick_c.png"),
            ("rotate",))))


# The other systems. Sizes and distances are in the screen's short side,
# so that a landscape and a portrait page share them.

RECT_IMAGES = {}


def image(label, shape):
    """The picture of a button for loaders that do not draw it, made by
    make_images.sh"""
    neo = {"A": "button_a", "B": "button_b", "X": "button_x",
           "Y": "button_y", "L1": "button_l1", "R1": "button_r1",
           "L2": "button_l2", "R2": "button_r2", "L3": "button_l3",
           "R3": "button_r3", "ST": "button_start", "SEL": "button_select"}
    if label in neo and (shape == "rect") == (label[0] in "LR"):
        return NEO + neo[label] + ".png"
    if label in ("ST", "SEL"):
        return NEO + neo[label] + ".png"
    own = {"L": "button_l", "R": "button_r"}
    if shape == "rect" and label in own:
        return OWN + own[label] + ".png"
    name = "pad_%s_%s" % (shape, label.strip("@").lower().replace(" ", "_"))
    RECT_IMAGES[name] = (shape, label)
    return OWN + name + ".png"


class Page:
    def __init__(self, landscape):
        self.wide = landscape
        self.lines = []
        self.n = 0

    def size(self, w, h):
        return (w / LANDSCAPE, h) if self.wide else (w, h * PORTRAIT)

    def add(self, action, x, y, shape, w, h, picture=None, **extra):
        desc(self.lines, 0, self.n, spec(action, x, y, shape,
             *self.size(w, h)), picture, **extra)
        self.n += 1

    def dpad(self, x, y, scale=1.0):
        dpad = cluster(True)[0]
        # Upright, the menu button is by its top right corner
        side = {} if self.wide or scale != 1.0 else {"reach_right": 1.3}
        self.add("dpad_area", x, y, "rect", 0.159259 * scale,
                 0.159259 * scale, reach_x=1.9 if scale == 1.0 else 1.3,
                 reach_y=1.6 if scale == 1.0 else 1.3, range_mod=1.4,
                 range_mod_exclusive="true", **side)
        for action, dx, dy, w, h, picture in dpad:
            dx, dy = self.size(dx * LANDSCAPE * scale, dy * scale)
            self.add(action, x + dx, y + dy, "rect", w * LANDSCAPE * scale,
                     h * scale, NEO + picture + ".png" if picture else None,
                     reach_x=0)

    def diamond(self, x, y, labels, names, group="Face Buttons"):
        """Right, bottom, top and left, which send a, b, x and y"""
        self.add("abxy_area", x, y, "rect", 0.159259, 0.159259,
                 reach_x=1.6, reach_y=1.5, range_mod=1.1,
                 range_mod_exclusive="true")
        r = 0.10134
        for action, label, name, dx, dy in zip(
                "abxy", labels, names, (r, 0, 0, -r), (0, r, -r, 0)):
            ox, oy = self.size(dx, dy)
            extra = {"name": '"%s"' % name}
            if label != action.upper():
                extra["label"] = '"%s"' % label
            self.add(action, x + ox, y + oy, "radial", 0.06119, 0.06119,
                     image(label, "round"), reach_x=0, **extra)

    def cluster(self, x, y, buttons, both=(), group="Face Buttons"):
        """@buttons: (action, label, name, dx, dy, half size). Between
        each pair in @both a spot that presses the two, which also makes
        them one control"""
        for i, (action, label, name, dx, dy, r) in enumerate(buttons):
            ox, oy = self.size(dx, dy)
            extra = {"name": '"%s"' % name, "label": '"%s"' % label,
                     "draw": '"round"'}
            if i == 0 and len(buttons) > 1:
                extra["group"] = '"%s"' % group
            self.add(action, x + ox, y + oy, "radial", r, r,
                     image(label, "round"), reach_x=1.25, reach_y=1.25,
                     **extra)
        for i, k in both:
            a, b = buttons[i], buttons[k]
            dx, dy = b[3] - a[3], b[4] - a[4]
            dist = (dx * dx + dy * dy) ** 0.5
            # The middle of the room between them, a little into each
            mid = (a[5] + (dist - a[5] - b[5]) * 0.5) / dist
            r = max(dist - a[5] - b[5], 0) * 0.5 + 0.018
            ox, oy = self.size(a[3] + dx * mid, a[4] + dy * mid)
            self.add("%s|%s" % (a[0], b[0]), x + ox, y + oy, "radial", r, r,
                     reach_x=1.0)

    def side(self, action, label, name, x, y, shape="rect", w=0.05354,
             h=0.04589):
        """A shoulder button, or Start and its like"""
        extra = {"label": '"%s"' % label, "name": '"%s"' % name,
                 "draw": '"%s"' % shape}
        self.add(action, x, y, "rect", w, h, image(label, shape),
                 reach_x=1.3, reach_y=1.4, exclusive="true", **extra)

    def stick(self, action, x, y, scale=1.0, label=""):
        self.add(action, x, y, "radial", 0.15488 * scale, 0.15488 * scale,
                 NEO + "analog_bg.png", saturate_pct=1000000.0, reach_x=0)
        extra = {"label": '"%s"' % label} if label else {}
        self.add(action, x, y, "radial", 0.08987 * scale, 0.08987 * scale,
                 OWN + "analog_stick_c.png" if label
                 else NEO + "analog_stick.png",
                 movable="true", reach_x=1.3, reach_y=1.3, range_mod=3.0,
                 range_mod_exclusive="true", **extra)

    def hot(self, action, x, y, picture, target=None, name=None):
        extra = {"next_target": '"%s"' % target} if target else {}
        if name:
            extra["name"] = '"%s"' % name
        self.add(action, x, y, "radial", 0.03824, 0.03824,
                 NEO + picture + ".png", reach_x=1.4, reach_y=1.4, **extra)

    def rotate(self, target):
        self.add("overlay_next", 2.5, 2.5, "radial", 0.1, 0.1,
                 next_target='"%s"' % target)


# Where things are: Default's places, landscape then portrait
WIDE = dict(pad=(0.0946, 0.5564), face=(0.9054, 0.5564),
            l=(0.0333, 0.2868), r=(0.9667, 0.2868),
            l2=(0.0333, 0.1692), r2=(0.9667, 0.1692),
            sel=(0.0333, 0.8184), st=(0.9667, 0.8184),
            # Start and Select where sticks take the corners
            mid_sel=(0.4600, 0.9500), mid_st=(0.5400, 0.9500),
            low_l=(0.2650, 0.8200), low_r=(0.7350, 0.8200),
            fast=(0.1000, 0.9560), hide=(0.9753, 0.9560),
            menu=(0.9000, 0.9560))
TALL = dict(pad=(0.2161, 0.6344), face=(0.7839, 0.6344),
            l=(0.0833, 0.4900), r=(0.9167, 0.4900),
            l2=(0.2200, 0.4900), r2=(0.7800, 0.4900),
            sel=(0.4006, 0.7817), st=(0.5994, 0.7817),
            mid_sel=(0.4006, 0.9699), mid_st=(0.5994, 0.9699),
            low_l=(0.2161, 0.8200), low_r=(0.7700, 0.8200),
            fast=(0.9465, 0.8935), hide=(0.9465, 0.9699),
            menu=(0.4998, 0.4900))


def system(out, title, draw, extra=()):
    """@draw(page, places) puts the system's controls on a page; @extra:
    (action, label, name, shape) for the editor to add"""
    head = ["# %s, for this build's gamepad of that name. Made by" % title,
            "# make_overlays.py.", "overlays = 5", ""]
    pages = []
    for i, name, other, at in ((0, "landscape", "portrait", WIDE),
                               (1, "portrait", "landscape", TALL)):
        page_header(head, i, name, PORTRAIT if i else LANDSCAPE, "true")
        p = Page(i == 0)
        draw(p, at)
        p.hot("toggle_fast_forward", *at["fast"], "hotkey_fast_forward")
        p.hot("overlay_next", *at["hide"], "hotkey_hide", "hidden-" + name,
              "Hide Controls")
        p.hot("menu_toggle", *at["menu"], "hotkey_menu")
        p.rotate(other)
        pages.append((i, name, p))
    for i, name, other, at in ((2, "landscape", "portrait", WIDE),
                               (3, "portrait", "landscape", TALL)):
        page_header(head, i, "hidden-" + name,
                    PORTRAIT if i == 3 else LANDSCAPE, "true")
        p = Page(i == 2)
        p.hot("overlay_next", *at["hide"], "hotkey_show", name,
              "Show Controls")
        p.rotate("hidden-" + other)
        pages.append((i, "hidden-" + name, p))
    # Never shown: controls the touch layout editor can add
    for i, wide in ((4, True), (5, False)):
        name = "landscape-extras" if wide else "portrait-extras"
        page_header(head, i, name, LANDSCAPE if wide else PORTRAIT, "true")
        p = Page(wide)
        k = 0
        for action, label, called, shape in extra:
            x, y = (0.1 + 0.12 * k, 0.3)
            if shape == "round":
                p.cluster(x, y, [(action, label, called, 0, 0, 0.055)])
            else:
                p.side(action, label, called, x, y)
            k += 1
        for k, (action, picture) in enumerate((
                ("save_state", "savestate"), ("load_state", "loadstate"),
                ("turbo_enable", "turbo"), ("hold_enable", "hold"),
                ("osk_toggle", "osk"))):
            p.hot(action, 0.1 + 0.15 * k, 0.7, picture)
        pages.append((i, name, p))
    head[2] = "overlays = %d" % len(pages)
    body = []
    for i, name, p in pages:
        body += ["", "## Overlay %d: %s" % (i, name),
                 "overlay%d_descs = %d" % (i, p.n)]
        body += [l.replace("overlay0_", "overlay%d_" % i, 1) for l in p.lines]
    with open(out, "w") as f:
        f.write("\n".join(head + body) + "\n")


def start(p, at, label="ST", name="Start", where="st"):
    p.side("start", label, name, *at[where], "round", h=0.03824)


def select(p, at, label="SEL", name="Select", where="sel"):
    p.side("select", label, name, *at[where], "round", h=0.03824)


def shoulders(p, at, l=("l", "L", "L Button"), r=("r", "R", "R Button")):
    p.side(*l, *at["l"])
    p.side(*r, *at["r"])


def two(p, at, left, right):
    """Two big buttons, the right one higher, as on a Game Boy"""
    p.cluster(*at["face"], [(*left, -0.088, 0.045, 0.078),
                            (*right, 0.088, -0.045, 0.078)], [(0, 1)])


def game_boy(p, at):
    p.dpad(*at["pad"])
    two(p, at, ("b", "B", "B Button"), ("a", "A", "A Button"))
    select(p, at)
    start(p, at)


def gba(p, at):
    game_boy(p, at)
    shoulders(p, at)


def nes(p, at):
    p.dpad(*at["pad"])
    # Side by side
    p.cluster(*at["face"], [("b", "B", "B Button", -0.088, 0, 0.078),
                            ("a", "A", "A Button", 0.088, 0, 0.078)], [(0, 1)])
    select(p, at)
    start(p, at)


def snes(p, at):
    p.dpad(*at["pad"])
    p.diamond(*at["face"], "ABXY",
              ["%s Button" % c for c in "ABXY"])
    shoulders(p, at)
    select(p, at)
    start(p, at)


def n64(p, at):
    p.stick("analog_left", *at["pad"])
    p.dpad(*at["low_l"], 0.72)
    # The C buttons are the right stick to the cores, so that they can be
    # pressed with the others held
    x, y = at["face"]
    y -= 0.05 if p.wide else 0.02
    c = 0.088
    p.cluster(x, y, [("r_x_minus", "@left", "C-Left", -c, 0, 0.05),
                     ("r_y_minus", "@up", "C-Up", 0, -c, 0.05),
                     ("r_x_plus", "@right", "C-Right", c, 0, 0.05),
                     ("r_y_plus", "@down", "C-Down", 0, c, 0.05)],
              [(0, 1), (1, 2), (2, 3), (3, 0)], "C Buttons")
    x, y = at["low_r"]
    p.cluster(x + (0.05 if p.wide else -0.05), y - 0.005,
              [("y", "B", "B Button", -0.075, -0.05, 0.062),
               ("b", "A", "A Button", 0.075, 0.03, 0.072)],
              [(0, 1)], "A and B")
    p.side("l2", "Z", "Z Button", *at["l"])
    p.side("l", "L", "L Button", *at["l2"])
    p.side("r", "R", "R Button", *at["r"])
    start(p, at, where="mid_st")


def gamecube(p, at):
    p.stick("analog_left", *at["pad"])
    p.dpad(*at["low_l"], 0.72)
    x, y = at["face"]
    p.cluster(x - (0.014 if p.wide else 0), y, [
        ("a", "A", "A Button", -0.005, 0.01, 0.08),
        ("b", "B", "B Button", -0.115, 0.095, 0.05),
        ("y", "Y", "Y Button", -0.04, -0.13, 0.05),
        ("x", "X", "X Button", 0.13, -0.045, 0.05)],
        [(0, 1), (0, 2), (0, 3)])
    p.stick("analog_right", *at["low_r"], 0.735, "C")
    p.side("l2", "L", "L Trigger", *at["l"])
    p.side("r2", "R", "R Trigger", *at["r"])
    p.side("r", "Z", "Z Button", *at["r2"])
    start(p, at, where="mid_st")


def row(labels, actions, y, r=0.062, step=0.135, tilt=0.03):
    """Three buttons in a row, the right ones higher"""
    return [(a, l, "%s Button" % l, (i - 1) * step, y + (1 - i) * tilt, r)
            for i, (a, l) in enumerate(zip(actions, labels))]


def genesis(p, at):
    p.dpad(*at["pad"])
    x, y = at["face"]
    p.cluster(x - (0.02 if p.wide else 0.02), y, row("ABC", "yba", 0),
              [(0, 1), (1, 2)])
    start(p, at)


def six(p, at, bottom, top, names=None):
    x, y = at["face"]
    b = row(top[0], top[1], -0.075, 0.056) + row(
        bottom[0], bottom[1], 0.075, 0.062)
    p.cluster(x - 0.02, y, b,
              [(0, 1), (1, 2), (3, 4), (4, 5), (0, 3), (1, 4), (2, 5)])


def genesis6(p, at):
    p.dpad(*at["pad"])
    six(p, at, ("ABC", "yba"), ("XYZ", "lxr"))
    select(p, at, "MODE", "Mode")
    start(p, at)


def saturn(p, at):
    p.dpad(*at["pad"])
    six(p, at, ("ABC", "bar"), ("XYZ", "yxl"))
    p.side("l2", "L", "L Trigger", *at["l"])
    p.side("r2", "R", "R Trigger", *at["r"])
    start(p, at)


def dreamcast(p, at):
    p.stick("analog_left", *at["pad"])
    p.dpad(*at["low_l"], 0.72)
    p.diamond(*at["face"], "BAYX", ["%s Button" % c for c in "BAYX"])
    p.side("l2", "L", "L Trigger", *at["l"])
    p.side("r2", "R", "R Trigger", *at["r"])
    start(p, at, where="mid_st")


def master_system(p, at):
    p.dpad(*at["pad"])
    p.cluster(*at["face"], [("b", "1", "Button 1", -0.088, 0, 0.078),
                            ("a", "2", "Button 2", 0.088, 0, 0.078)], [(0, 1)])
    start(p, at, name="Start / Pause")


SHAPES = (("@circle", "@cross", "@triangle", "@square"),
          ("Circle", "Cross", "Triangle", "Square"))


def playstation(p, at):
    p.dpad(*at["pad"])
    p.diamond(*at["face"], *SHAPES)
    p.stick("analog_left", *at["low_l"], 0.735)
    p.stick("analog_right", *at["low_r"], 0.735)
    for c in ("l", "r"):
        p.side(c, c.upper() + "1", c.upper() + "1", *at[c])
        p.side(c + "2", c.upper() + "2", c.upper() + "2", *at[c + "2"])
    select(p, at, where="mid_sel")
    start(p, at, where="mid_st")


def psp(p, at):
    p.dpad(*at["pad"])
    p.diamond(*at["face"], *SHAPES)
    p.stick("analog_left", *at["low_l"], 0.735)
    shoulders(p, at)
    select(p, at, where="mid_sel")
    start(p, at, where="mid_st")


def pc_engine(p, at):
    p.dpad(*at["pad"])
    two(p, at, ("b", "II", "Button II"), ("a", "I", "Button I"))
    select(p, at)
    start(p, at, "RUN", "Run")


def neo_geo(p, at):
    p.dpad(*at["pad"])
    # A B C D in an arc, as on the arcade's panel
    x, y = at["face"]
    p.cluster(x - (0.016 if p.wide else 0), y, [
        ("b", "A", "A Button", -0.155, 0.105, 0.058),
        ("a", "B", "B Button", -0.075, -0.005, 0.058),
        ("y", "C", "C Button", 0.045, -0.055, 0.058),
        ("x", "D", "D Button", 0.125, 0.045, 0.058)],
        [(0, 1), (1, 2), (2, 3)])
    select(p, at, "COIN", "Coin / Select")
    start(p, at)


def neo_geo_pocket(p, at):
    p.dpad(*at["pad"])
    two(p, at, ("b", "A", "A Button"), ("a", "B", "B Button"))
    start(p, at, "OPT", "Option")


def arcade(p, at):
    p.dpad(*at["pad"])
    x, y = at["face"]
    # Numbered as the cores number them; the top row is the punches and
    # the bottom one the kicks of games with six
    b = row("345", "yxl", -0.075, 0.06) + row("126", "bar", 0.075, 0.06)
    b = [(a, l, "Button %s" % l, dx, dy, r) for a, l, n, dx, dy, r in b]
    p.cluster(x - 0.02, y, b,
              [(0, 1), (1, 2), (3, 4), (4, 5), (0, 3), (1, 4), (2, 5)])
    select(p, at, "COIN", "Coin")
    start(p, at)


L3R3 = (("l3", "L3", "L3", "rect"), ("r3", "R3", "R3", "rect"))

# Each gamepad's overlay by its first system, and the other systems it
# is for: input_overlay_builtin_systems in input_overlay_layout.c
SYSTEMS = (
    ("Nintendo - Game Boy", ("Nintendo - Game Boy Color",), game_boy, ()),
    ("Nintendo - Game Boy Advance", (), gba, ()),
    ("Nintendo - Nintendo Entertainment System",
     ("Nintendo - Family Computer Disk System",), nes, ()),
    ("Nintendo - Super Nintendo Entertainment System",
     ("Nintendo - Satellaview", "Nintendo - Sufami Turbo"), snes, ()),
    ("Nintendo - Nintendo 64", ("Nintendo - Nintendo 64DD",), n64, ()),
    ("Nintendo - GameCube", (), gamecube, (
        ("l3", "L-", "L Trigger (Half)", "rect"),
        ("r3", "R-", "R Trigger (Half)", "rect"))),
    ("Sega - Mega Drive - Genesis",
     ("Sega - 32X", "Sega - Mega-CD - Sega CD"), genesis, ()),
    ("Sega - Mega Drive - Genesis (6-Button)", (), genesis6, ()),
    ("Sega - Saturn", (), saturn, ()),
    ("Sega - Dreamcast", (), dreamcast, ()),
    ("Sega - Master System - Mark III",
     ("Sega - Game Gear", "Sega - SG-1000"), master_system, ()),
    ("Sony - PlayStation", ("Sony - PlayStation 2",), playstation, L3R3),
    ("Sony - PlayStation Portable",
     ("Sony - PlayStation Portable (PSN)",), psp, ()),
    ("NEC - PC Engine - TurboGrafx 16",
     ("NEC - PC Engine CD - TurboGrafx-CD", "NEC - PC Engine SuperGrafx"),
     pc_engine, (("y", "III", "Button III", "round"),
                 ("x", "IV", "Button IV", "round"),
                 ("l", "V", "Button V", "round"),
                 ("r", "VI", "Button VI", "round"))),
    ("SNK - Neo Geo", ("SNK - Neo Geo CD",), neo_geo, ()),
    ("SNK - Neo Geo Pocket", ("SNK - Neo Geo Pocket Color",),
     neo_geo_pocket, ()),
    ("FBNeo - Arcade Games",
     ("MAME", "MAME 2000", "MAME 2003", "MAME 2003-Plus", "MAME 2010",
      "MAME 2015", "MAME 2016", "HBMAME"), arcade, ()),
)


if __name__ == "__main__":
    import os
    out = sys.argv[1]
    ds(os.path.join(out, "Nintendo - Nintendo DS.cfg"))
    n3ds(os.path.join(out, "Nintendo - Nintendo 3DS.cfg"))
    same = ["Nintendo - Nintendo DS=Nintendo - Nintendo DSi"]
    for name, others, draw, extra in SYSTEMS:
        system(os.path.join(out, name + ".cfg"), name, draw, extra)
        same += ["%s=%s" % (name, o) for o in others]
    # For bundle_assets.sh: the overlays copied for other systems
    with open(os.path.join(out, "same_as.txt"), "w") as f:
        f.write("\n".join(same) + "\n")
    # For make_images.sh: the pictures to draw
    with open(os.path.join(out, "images.txt"), "w") as f:
        for name in sorted(RECT_IMAGES):
            f.write("%s %s %s\n" % ((name,) + RECT_IMAGES[name]))
