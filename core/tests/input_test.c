/* The 5200's controls: keypad keys and START/PAUSE/RESET reach POKEY (the
   keypad's KBCODE and the IRQ), the stick's digital and analog paths reach the
   POT lines, fire reaches the trigger, bindings steal and persist. No ROM. */
#include "input_merge.h"
#include "test_util.h"

static int kbcode(a52session *s) { return test_peek(s, 0xE809); }   /* POKEY KBCODE */

/* A cartridge that reads POT0 with the controllers' pots off (CONSOL bit 2
   clear), then on, over and over: to $1000 and $1001, counting at $1002. */
static void write_pot_cart(const char *path)
{
    static const uint8_t code[] = {
        0x78, 0xD8, 0xA9, 0x00, 0x8D, 0x0E, 0xD4,       /* sei, cld, NMIs off */
        0xA9, 0x03, 0x8D, 0x0F, 0xE8,                   /* SKCTL: slow pots */
        0xA9, 0x00, 0x8D, 0x1F, 0xC0, 0x20, 0x2E, 0x40, /* $400C: pots off, scan */
        0xAD, 0x00, 0xE8, 0x8D, 0x00, 0x10,
        0xA9, 0x04, 0x8D, 0x1F, 0xC0, 0x20, 0x2E, 0x40, /* pots on, scan */
        0xAD, 0x00, 0xE8, 0x8D, 0x01, 0x10,
        0xEE, 0x02, 0x10, 0x4C, 0x0C, 0x40,
        0x8D, 0x0B, 0xE8, 0xA2, 0x03,                   /* $402E: POTGO, three frames */
        0xAD, 0x0B, 0xD4, 0xD0, 0xFB, 0xAD, 0x0B, 0xD4, 0xF0, 0xFB,
        0xCA, 0xD0, 0xF3, 0x60,
    };
    static uint8_t img[0x8000];
    FILE *fp = fopen(path, "wb");

    CHECK(fp, "write %s", path);
    memcpy(img, code, sizeof code);
    img[0x7FFD] = 0xFF;                                 /* no title screen */
    img[0x7FFE] = 0x00;
    img[0x7FFF] = 0x40;
    CHECK(fwrite(img, 1, sizeof img, fp) == sizeof img, "write cart");
    fclose(fp);
}

static void pots_off_test(void)
{
    char dir[512], path[600];
    a52session *s = test_session("pots");
    int n;

    CHECK(s, "session");
    test_tmpdir(dir, sizeof dir, "potcart");
    snprintf(path, sizeof path, "%s/pots.a52", dir);
    write_pot_cart(path);
    test_start_cart(s, 0, path);
    a52session_stick_set(s, 0, -60, 0);
    CHECK(test_wait_frames(s, 60), "runs");
    n = test_peek(s, 0x1002);
    CHECK(test_wait_frames(s, 30), "runs");
    CHECK(test_peek(s, 0x1002) != n, "the cartridge runs");
    CHECK(test_peek(s, 0x1000) == 228, "pots off: %d", test_peek(s, 0x1000));
    CHECK(test_peek(s, 0x1001) == 114 - 60 * 106 / 127, "pots on: %d", test_peek(s, 0x1001));
    a52session_stop(s);
    a52session_free(s);
}

int main(void)
{
    a52session *s = test_session("input");
    a52_binding b;
    char stolen[200], name[64];
    int x, y, n, i;
    float w, h;
    const a52_keycap *caps;

    CHECK(s, "session");
    /* defaults: arrows + space, F3-F5, digits */
    b = a52session_binding_get(s, A52_TARGET_PORT(0, A52_ACT_UP));
    CHECK(b.keysym == A52_KEYSYM_UP, "up is the Up arrow");
    CHECK(a52session_target_for_key(s, '5') == A52_TARGET_KEY(A52_KEY_5), "5");
    CHECK(a52session_target_for_key(s, A52_KEYSYM_F5) == A52_TARGET_KEY(A52_KEY_RESET), "F5 is RESET");
    CHECK(a52session_target_for_key(s, A52_KEYSYM_F4) == A52_TARGET_KEY(A52_KEY_START), "F4 is START");
    CHECK(a52session_target_for_key(s, A52_KEYSYM_F3) == A52_TARGET_KEY(A52_KEY_PAUSE), "F3 is PAUSE");
    CHECK(a52session_key_sysaction(s, '5') == -1, "5 is no system action");
    CHECK(a52session_target_for_button(s, 0, A52_PAD_BTN_START) == A52_TARGET_KEY(A52_KEY_START), "pad start");
    CHECK(a52session_target_for_button(s, 2, A52_PAD_BTN_SOUTH) == A52_TARGET_PORT(2, A52_ACT_FIRE), "port 3 fire");

    /* stealing */
    a52session_binding_set_key(s, A52_TARGET_PORT(1, A52_ACT_UP), 'w', stolen, sizeof stolen);
    CHECK(stolen[0] == 0, "w was free");
    a52session_binding_set_key(s, A52_TARGET_PORT(1, A52_ACT_DOWN), 'w', stolen, sizeof stolen);
    CHECK(strstr(stolen, "Controller 2: Up"), "stolen: %s", stolen);
    CHECK(a52session_target_for_key(s, 'W') == A52_TARGET_PORT(1, A52_ACT_DOWN), "folded");
    a52session_bindings_reset(s);
    CHECK(a52session_target_for_key(s, 'w') == -1, "reset");
    a52session_keysym_name(A52_KEYSYM_F4, name, sizeof name);
    CHECK(!strcmp(name, "F4"), "name %s", name);
    CHECK(!strcmp(a52_target_name(A52_TARGET_KEY(A52_KEY_HASH)), "Key #"), "target name");
    CHECK(!strcmp(a52_key_label(A52_KEY_RESET), "RESET"), "label");

    /* the panel */
    caps = a52session_keyboard_layout(&n, &w, &h);
    CHECK(n == A52_KEY_COUNT && w > 0 && h > 0, "layout");
    for (i = 0; i < n; i++)
        CHECK(caps[i].key == i && caps[i].w > 0, "cap %d", i);

    test_start(s, 0);
    CHECK(test_wait_frames(s, 30), "runs");

    /* a keypad key: POKEY's KBCODE changes while it is held, and a tap too short for a
       frame still lands */
    a52session_press(s, A52_TARGET_KEY(A52_KEY_5), 1);
    a52session_press(s, A52_TARGET_KEY(A52_KEY_5), 0);
    CHECK(test_wait_frames(s, 6), "frames");
    a52session_press(s, A52_TARGET_KEY(A52_KEY_START), 1);
    CHECK(a52session_keys_held(s) & (1u << A52_KEY_START), "held mask");
    CHECK(test_wait_frames(s, 4), "frames");
    CHECK(kbcode(s) != 0, "KBCODE after START (%02X)", kbcode(s));
    a52session_press(s, A52_TARGET_KEY(A52_KEY_START), 0);
    a52session_release_all(s);
    CHECK(a52session_keys_held(s) == 0, "released");

    /* the stick: digital drives full deflection, the pointer overrides */
    a52session_press(s, A52_TARGET_PORT(0, A52_ACT_RIGHT), 1);
    a52session_stick_get(s, 0, &x, &y);
    CHECK(x == 127 && y == 0, "digital right %d,%d", x, y);
    CHECK(a52session_buttons_held(s, 0) == (1u << A52_ACT_RIGHT), "held bits");
    a52session_press(s, A52_TARGET_PORT(0, A52_ACT_RIGHT), 0);
    a52session_stick_set(s, 1, -60, 30);
    a52session_stick_get(s, 1, &x, &y);
    CHECK(x == -60 && y == 30, "analog %d,%d", x, y);
    a52session_stick_set(s, 1, 500, -500);
    a52session_stick_get(s, 1, &x, &y);
    CHECK(x == 127 && y == -127, "clamped %d,%d", x, y);
    a52session_stick_set(s, 1, 0, 0);
    CHECK(test_wait_frames(s, 3), "frames");

    /* sources: each lets go of its own hold only; opposed directions cancel */
    a52session_clear_held(s);
    a52session_key(s, A52_KEYSYM_RIGHT, 1);
    a52session_press(s, A52_TARGET_PORT(0, A52_ACT_RIGHT), 1);
    a52session_key(s, A52_KEYSYM_RIGHT, 0);
    CHECK(a52session_buttons_held(s, 0) == (1u << A52_ACT_RIGHT), "the key letting go leaves the window's right");
    a52session_press(s, A52_TARGET_PORT(0, A52_ACT_LEFT), 1);
    CHECK(a52session_buttons_held(s, 0) == 0, "left and right together are neither");
    a52session_stick_get(s, 0, &x, &y);
    CHECK(x == 0 && y == 0, "and the stick is centred");
    a52session_press(s, A52_TARGET_PORT(0, A52_ACT_LEFT), 0);
    a52session_press(s, A52_TARGET_PORT(0, A52_ACT_RIGHT), 0);
    CHECK(a52session_buttons_held(s, 0) == 0, "all let go");
    a52session_key(s, A52_KEYSYM_SPACE, 1);
    a52session_press(s, A52_TARGET_KEY(A52_KEY_5), 1);
    input_press(s, A52_SRC_PAD(2), A52_TARGET_KEY(A52_KEY_5), 1);
    a52session_release_all(s);
    CHECK(a52session_buttons_held(s, 0) == 0, "release_all lets go of the keyboard's fire");
    CHECK(a52session_target_held(s, A52_TARGET_KEY(A52_KEY_5)) == 1, "but not the window's key or the pad's");
    a52session_release_pointer(s);
    CHECK(a52session_target_held(s, A52_TARGET_KEY(A52_KEY_5)) == 1, "the pad still holds 5");
    input_pad_clear(s, 2);
    CHECK(a52session_target_held(s, A52_TARGET_KEY(A52_KEY_5)) == 0, "a pad cleared lets go of its own");
    CHECK(a52session_target_held(s, A52_TARGET_SYSACT(A52_SYSACT_WARP)) == 0, "a system action is never held");

    /* the analog stick per source: the strongest deflection wins */
    input_stick(s, A52_SRC_STICK(0), 2, -90, 40);
    a52session_stick_get(s, 2, &x, &y);
    CHECK(x == -90 && y == 40, "a pad's deflection %d,%d", x, y);
    a52session_stick_set(s, 2, 0, 0);
    a52session_stick_get(s, 2, &x, &y);
    CHECK(x == -90 && y == 40, "the window's drag letting go does not cancel it");
    a52session_stick_set(s, 2, 100, 100);
    a52session_stick_get(s, 2, &x, &y);
    CHECK(x == 100 && y == 100, "a harder drag wins");
    input_stick(s, A52_SRC_STICK(1), 2, 127, 127);
    a52session_stick_get(s, 2, &x, &y);
    CHECK(x == 127 && y == 127, "and a second pad's full deflection beats it");
    input_pad_clear(s, 1);
    a52session_stick_get(s, 2, &x, &y);
    CHECK(x == 100 && y == 100, "the pad gone, the drag is what is left");
    a52session_release_pointer(s);
    input_pad_clear(s, 0);
    a52session_stick_get(s, 2, &x, &y);
    CHECK(x == 0 && y == 0, "everything released: centred");
    a52session_stick_get(s, 4, &x, &y);
    CHECK(x == 0 && y == 0, "no port 5");
    CHECK(a52session_active_ports(s) == 4, "four controllers with the built-in BIOS");

    /* fire 2 and fire reach the machine without a crash; the console keeps running */
    a52session_press(s, A52_TARGET_PORT(0, A52_ACT_FIRE), 1);
    a52session_press(s, A52_TARGET_PORT(3, A52_ACT_FIRE2), 1);
    CHECK(test_wait_frames(s, 4), "frames");
    a52session_clear_held(s);
    CHECK(a52session_buttons_held(s, 0) == 0 && a52session_buttons_held(s, 3) == 0, "clear_held");
    a52session_set_analog(s, 0);
    CHECK(a52session_get_int(s, "analog_stick", 1) == 0, "analog setting");

    a52session_stop(s);
    a52session_free(s);
    pots_off_test();
    puts("input: ok");
    return 0;
}
