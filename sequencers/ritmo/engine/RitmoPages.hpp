// SPDX-License-Identifier: GPL-3.0-only
// RitmoPages.hpp - Maquina Ritmo's CLAP remote-controls pages (what Bitwig shows), from
// RitmoLayout.hpp. Include where ClapRemotePage is declared (Plugin.cpp: DPF patch 0002;
// tools/clap_remote_check).
#pragma once

#include "RitmoLayout.hpp"

#define RITMO_CLAP_PAGE(title, zynA, zynB, a, b, c, d, e, f, g, h) { title, { a, b, c, d, e, f, g, h } },
static const ClapRemotePage k_ritmo_remote_pages[] = { RITMO_PAGES(RITMO_CLAP_PAGE) };
#undef RITMO_CLAP_PAGE
