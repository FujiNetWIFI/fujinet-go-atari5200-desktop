/*
 * A52SettingsWindow -- see SettingsWindow.h.
 *
 * The panes come from a52session_pref's table, as in the other frontends; BIOS
 * also has the Import buttons and every slot. The picture, the sound and the
 * controllers apply at once; the console's own options are applied together by
 * one power cycle when the window closes, and the host's options (FujiNet,
 * sound, gamepads) by a session restart.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#import "SettingsWindow.h"

#import "BiosImport.h"
#import "help/HelpWindow.h"

#include <stdio.h>

/* ---- the table ----------------------------------------------------------- */

static FujiPref rowPref(int i)
{
    static const FujiPrefType types[] = {
        [A52_PREF_BOOL] = FujiPrefBool, [A52_PREF_CHOICE] = FujiPrefChoice, [A52_PREF_INT] = FujiPrefInt,
        [A52_PREF_FILE] = FujiPrefFile, [A52_PREF_DIR] = FujiPrefFolder, [A52_PREF_TEXT] = FujiPrefText,
    };
    const a52_pref *p = a52session_pref(i);
    return (FujiPref){ p->key, p->page, p->group, p->label, p->help, types[p->type], p->applies };
}

static int rowEnabled(void *session, int i) { return a52session_pref_enabled(session, i); }
static const char *rowChoice(void *session, int i, int c) { return a52session_pref_choice(session, i, c); }
static int rowChoiceEnabled(void *session, int i, int c) { return a52session_pref_choice_enabled(session, i, c); }
static int rowGetChoice(void *session, int i) { return a52session_pref_get_choice(session, i); }
static void rowSetChoice(void *session, int i, int c) { a52session_pref_set_choice(session, i, c); }

static int rowGetInt(void *session, int i)
{
    const a52_pref *p = a52session_pref(i);
    return a52session_get_int(session, p->key, p->def);
}

static void rowSetInt(void *session, int i, int value)
{
    a52session_set_int(session, a52session_pref(i)->key, value);
}

static void rowRange(void *session, int i, int *min, int *max, int *step)
{
    (void)session;
    const a52_pref *p = a52session_pref(i);
    *min = p->min;
    *max = p->max;
    *step = p->step;
}

static void rowGetText(void *session, int i, char *text, int size)
{
    const a52_pref *p = a52session_pref(i);
    snprintf(text, (size_t)size, "%s", p->type == A52_PREF_TEXT ? a52session_pref_get_text(session, i)
                                                          : a52session_get_str(session, p->key, ""));
}

static int rowSetText(void *session, int i, const char *text, char *why, int size)
{
    const a52_pref *p = a52session_pref(i);
    if (p->type == A52_PREF_TEXT) return a52session_pref_set_text(session, i, text, why, size);
    a52session_set_str(session, p->key, text);
    return 0;
}

static int rowApply(void *session) { return a52session_apply_settings(session); }
static void rowFlush(void *session) { a52session_settings_flush(session); }

static const FujiSettingsRows rows = {
    a52session_pref_count, rowPref, rowEnabled, rowChoice, rowChoiceEnabled, rowGetChoice, rowSetChoice,
    rowGetInt, rowSetInt, rowRange, rowGetText, rowSetText, a52session_pref_placeholder, rowApply, rowFlush,
};

FUJI_SETTINGS_STORE(store, a52session);
FUJI_SETTINGS_PADS(pads, a52session);

@implementation A52SettingsWindow {
    a52session *_session;
    NSMutableArray<NSTextField *> *_slots;
    NSMutableArray<NSButton *> *_removes;
}

+ (NSArray<NSString *> *)paneNames { return FujiSettingsPages(&rows); }

- (instancetype)initWithSession:(a52session *)session
{
    self = [super initWithSession:session store:&store pads:&pads rows:&rows];
    if (!self) return nil;
    _session = session;
    return self;
}

- (NSButton *)helpButton { return A52HelpButton(nil); }
- (void)setHelpContext:(NSString *)context { A52SetHelpContext(self.window, context); }

- (void)resetBindings
{
    a52session_bindings_reset(_session);
    for (int pad = 0; pad < a52session_gamepad_count(_session); pad++)
        a52session_gamepad_assign(_session, pad, -1);
}

/* "Automatic", and a controller for each port the console has. */
- (NSArray<NSString *> *)plays
{
    NSMutableArray<NSString *> *names = [NSMutableArray arrayWithObject:@"Automatic"];
    for (int port = 0; port < a52session_active_ports(_session); port++)
        [names addObject:[NSString stringWithFormat:@"Controller %d", port + 1]];
    return names;
}

- (void)endPane:(NSString *)name into:(FujiSettingsForm *)form
{
    if ([name isEqual:@"Input"]) {
        [form beginGroup];
        [self addPads:[self plays] label:@"Plays as" into:form];
        [form addNote:@"Applies at once."];
        [form beginGroup];
        [self addControlsInto:form];
    } else if ([name isEqual:@"BIOS"]) {
        [self addSlotsInto:form];
    }
}

/* ---- BIOS ---------------------------------------------------------------- */

- (void)addSlotsInto:(FujiSettingsForm *)form
{
    [form beginGroup];
    [form addButtons:@[
        [NSButton buttonWithTitle:@"Import Files\u2026" target:self action:@selector(importFiles)],
        [NSButton buttonWithTitle:@"Import ZIP\u2026" target:self action:@selector(importZip)],
        [NSButton buttonWithTitle:@"Import Folder\u2026" target:self action:@selector(importFolder)],
    ]];
    [form addNote:[NSString stringWithFormat:
        @"The real BIOS images are recognised by size and checksum, in files, a ZIP (MAME's "
        @"a5200.zip works) or a folder; the rest is ignored. Kept in %s.",
        a52session_roms_path(_session)]];
    form.wide = YES;
    _slots = [NSMutableArray array];
    _removes = [NSMutableArray array];
    NSString *group = nil;
    for (int i = 0; i < a52session_rom_slot_count(); i++) {
        const a52_rom_slot *slot = a52session_rom_slot(i);
        if (![@(slot->group) isEqual:group]) [form addHeading:group = @(slot->group)];
        NSButton *import = [NSButton buttonWithTitle:@"Import\u2026" target:self
                                              action:@selector(importSlot:)];
        NSButton *drop = [NSButton buttonWithTitle:@"Remove" target:self action:@selector(removeSlot:)];
        import.tag = drop.tag = i;
        import.toolTip = [NSString stringWithFormat:@"%u bytes", (unsigned)slot->size];
        [_slots addObject:[form addSlot:@(slot->name) buttons:@[ import, drop ]]];
        [_removes addObject:drop];
    }
}

- (void)refreshRows
{
    [super refreshRows];
    for (NSUInteger i = 0; i < _slots.count; i++) {
        const BOOL have = a52session_rom_available(_session, (int)i) != 0;
        _slots[i].stringValue = have ? @"Imported" : @"Not imported";
        _removes[i].enabled = have;
    }
}

- (void)importHow:(A52BiosImportMode)mode
{
    __weak A52SettingsWindow *weakSelf = self;
    A52ImportBios(_session, self.window, mode, ^(int imported) { (void)imported; [weakSelf refreshRows]; });
}

- (void)importFiles { [self importHow:A52BiosImportFiles]; }
- (void)importZip { [self importHow:A52BiosImportZip]; }
- (void)importFolder { [self importHow:A52BiosImportFolder]; }

- (void)importSlot:(NSButton *)sender
{
    __weak A52SettingsWindow *weakSelf = self;
    A52ImportBiosSlot(_session, self.window, (int)sender.tag,
                      ^(int imported) { (void)imported; [weakSelf refreshRows]; });
}

- (void)removeSlot:(NSButton *)sender
{
    a52session_rom_remove(_session, (int)sender.tag);
    /* the console goes back to the built-in BIOS at its next power cycle */
    if (self.pending < A52_APPLY_POWER) self.pending = A52_APPLY_POWER;
    [self refreshRows];
}
@end
