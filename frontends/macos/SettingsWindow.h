/*
 * A52SettingsWindow -- the Settings window: Video, Audio, Input, BIOS and
 * FujiNet. A toolbar picks the pane, and the window is as tall as it.
 * SettingsWindow.m says when each setting applies; the panes are made from
 * a52session_pref's table.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#import "settings/SettingsTable.h"

#include "a52session.h"

@interface A52SettingsWindow : FujiSettingsTable
- (instancetype)initWithSession:(a52session *)session;
@end
