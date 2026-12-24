# VI-Radio host signature patterns - PPSA38500 (GTA VI) 01.002.001
#
# Licence: GPL-3.0-or-later (tool input; see src/sig_scan.c).
# Input for: sig_scan --eboot <decrypted eboot> --sigs <this file> --out <table.txt>
#
# Line format:
#   @<name> <hint-rva> <pattern>[|<alt1>[|<alt2>]] [check=u32|u64|u32rel|u64rel]
#
#   pattern  hex bytes, spaces optional, "??" or "?" = one wildcard byte, "-" = not
#            defined yet (the host pass must fill it before M1 acceptance).
#   hint     the RVA this fact must resolve to on 01.002.001. Used as a sanity check
#            only: a unique match elsewhere is reported as a hint mismatch, not used.
#   check=   optional: capture the value at match+0 and export a runtime check line.
#
# Why so many "-": a pattern cannot be authored without the decrypted eboot. The bytes
# we do have are the 01.002.001 site bytes already recorded in src/patches.h (they are
# facts, not guesses), so those entries are usable immediately. Everything else needs
# one host pass (docs/R0-SIGNATURE-LAYER.md, "update workflow").

# --- wave player / audio ---------------------------------------------------
# Slot 0 points at GenerateFrame (0x6049F0). The stored pointer is base-relative in a
# 0-based eboot ELF (0x006049F0) and absolute in a live/runtime dump (0x00A049F0);
# both are accepted as alternatives. check=u64rel exports the base-relative value.
@wave_player_vtable 0xa395598 f0 49 60 00 00 00 00 00|f0 49 a0 00 00 00 00 00 check=u64rel
@wave_player_generate 0x6049f0 55 48 89 e5 41 57 41 56 41 55 41 54 53 48 83 e4 e0 48 81 ec c0 03 00 00 48 89 e3 48 8b 35
@audio_engine 0xe7bb860 -
@audio_engine_tick 0xe7bcda8 -
@mixer 0xdd42b98 -
@mixer_pool 0xdd42bc0 -
# prologue known from src/patches.h:403: push rbp; mov rbp,rsp; push r14; push rbx.
@station_current_track 0x1b482b0 55 48 89 e5 41 56 53 48 83 3d 81 19 8a 08 00 49 check=u32
@callback_vtable 0xa2ee5a8 -

# --- radio manager ---------------------------------------------------------
@radio_mgr 0xdcec6c0 -
@radio_mgr.tuned 0xdced628 -
@radio_mgr.wheel 0xdced024 -
@radio_mgr.count 0xdcecf00 -
@radio_mgr.list 0xdcec700 -
@radio_mgr.vehicle 0xdced658 -
@radio_mgr.ui 0xdcec6c8 -
@radio_mgr.ui_count 0xdcec6d0 -
@radio_mgr.callbacks 0xdced438 -
@radio_mgr.radio_on 0xdced6c8 -

# --- text store ------------------------------------------------------------
@text_lookup_site 0x1f6b340 55 48 89 e5 41 57 41 56 41 55 41 54 53 48 83 ec 48 49 89 cf 49
@text_store.count 0xe76b244 -
@text_store.bitmap 0xe76b258 -
@text_store.pool 0xe76b238 -
@text_store.stride 0xe76b240 -
@text_store.lookup 0x8be9b30 89 f8 25 ?? ?? 3f 00 3d ?? ?? 3f 00 0f 84 f7 00
@text_map.group_count 0xe76b360 -
@text_map.groups 0xe76b368 -
@text_map.mask 0xe76b370 -

# --- icons -----------------------------------------------------------------
# src/viradio.c:2661: mov rsi,[rcx]; test rsi,rsi; je +0x28.
@icon_site 0x2402fb0 48 8b 31 48 85 f6 74 28 c5 f9 28 45 a0 49 8b 7d check=u64
@icon_index.buckets 0xe379c10 -
@icon_index.counts 0xe377c00 -
@icon_index.pages 0xe376c00 -
@icon_slots 0xe76f230 -
@icon_texture_vtable 0xa398c50 -
@ui_texture_vtable 0xa3e5c50 -

# --- input / script events / image -----------------------------------------
@pad0 0xe063630 -
@pad.held 0xe063660 -
@pad.prev 0xe063664 -
@script_events 0xe7688e0 -
@image.bss_end 0xe7c54e8 -
@import.error 0xa3ea5f0 -

# --- custom-radio patch sites ----------------------------------------------
# src/patches.h:395: mov r12,[rbp-0x10b8].
@retune_site 0xe4397c 4c 8b a5 48 ef ?? ?? 8b 8d 44 ef ?? ?? 44 8a bd check=u32
# src/patches.h:398/399: both quiet sites share the same 7 bytes, so neither is a
# unique pattern on its own. Fill with surrounding context from the eboot.
@quiet_site_a 0x6d9d0e 4c 8b a5 60 fd ?? ?? 85 db 0f 8f 03 17 00 00 49
@quiet_site_b 0x6dacb9 4c 8b a5 60 fd ?? ?? 85 db 75 0f 41 80 bc 24 60
# src/patches.h:401: idiv dword [rcx+0x964].
@random_pick_site 0x6ad1382 f7 b9 64 09 00 00 48 89 35 39 78 29 07 3b 91 40 check=u32
# src/patches.h:405: mov rax,[r15+r8*8+0x40]; mov rdx,[rax+0x368].
@next_station_site 0xe4416b 48 8b 44 d7 40 48 8b 90 68 03 00 00 check=u64
