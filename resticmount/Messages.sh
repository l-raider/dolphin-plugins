#!/bin/sh
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
# Translation extraction (KDE's scripty conventions): dolphin_resticmount.pot
$EXTRACTRC $(find src -name '*.ui' -o -name '*.kcfg') >> rc.cpp
$XGETTEXT $(find src -name '*.cpp') rc.cpp -o $podir/dolphin_resticmount.pot
rm -f rc.cpp
