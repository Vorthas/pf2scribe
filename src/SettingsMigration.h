// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#pragma once

// Settings saved under the program's earlier name are carried over once,
// the first time it runs as pf2scribe. The old file is left in place. Call
// after the application's organization and name are set.
void migrateSettings();
