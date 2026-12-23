/*
 * EU profile (CMake -DTT_EU=ON): the Europe release's default.xbe, lifted as it is.
 *
 * The port's own layer (menus.c, heroes.c, versus.c, options.c, net.c, twotowers_manual.c ...) is written against the
 * USA image's addresses and is not part of this build yet: the game runs as the disc made it. What the host
 * (main.c, twotowers_host.h, the Android activity, lang.c) still calls into that layer is answered here, with the
 * answers of a game nothing has been changed in.
 */
#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_funcs.h"

recomp_func_t twotowers_lookup_manual(uint32_t xbox_va) { (void)xbox_va; return (recomp_func_t)0; }
void tt_calltrace(uint32_t va) { (void)va; }
void tt_fps_init(void) {}
void tt_e3hud_init(void) {}
void tt_dump_dev(void) {}
void tt_texdump_place_init(void) {}
int tt_menu_pointer_active(void) { return 0; }
const char *tt_vs_music_donor(const char *level_of_file) { (void)level_of_file; return (const char *)0; }

/* ---- guest functions replaced (generate.py leaves these out of the lift: it reads this file) ---- */

/* The game's frame profiler (a thread of its own, started by 0x000E5D40, a category stack and per-category timers): it is
 * not safe with the host's threads and only feeds a developer timing display. Never started, the stop at the end of a
 * frame (0x000E6380) finds it off and returns; started, that stop waited for a state the profiler thread never reached. */
void sub_000E5D40(void) { esp += 4; }   /* start (cdecl, one argument) */

/* D3D's vblank handler (the DPC the NV2A interrupt's service routine queues; the USA image's is 0x0011DA80). It
 * acknowledges the vblank with a write-1-to-clear of PCRTC_INTR_0 and loops while PMC_INTR_0 still shows it: plain RAM
 * keeps a written 1 as it is, so the loop never ended (the dispatch lock it holds with it). The acknowledge is done here. */
extern void sub_0011F6F0_gen(void);
void sub_0011F6F0(void)
{
    MEM32(0xFD600100u) &= ~1u;
    MEM32(0xFD000100u) &= ~0x01000000u;
    sub_0011F6F0_gen();
    MEM32(0xFD600100u) &= ~1u;
}

/* The CRT memmove/memcpy itself (the USA image's is 0x00100F50; cdecl: dst, src, n -> dst). Its body is a nest of computed
 * jumps into the middle of itself, which the disassembler cannot follow: a copy returned half done (the overlapping backward
 * ones and the dword tails), and what it left behind was a game that ran on with a corrupted heap. The function's contract is
 * simple and total, so it is implemented here instead of lifted. Copies touching the MMIO apertures go element by element
 * through MEM8 so the trapped-register paths still see each access. */
#include <string.h>
void sub_001026D0(void)
{
    uint32_t dst = MEM32(esp + 4), src = MEM32(esp + 8), n = MEM32(esp + 12);

    if (n) {
        if (dst >= 0xFE000000u || src >= 0xFE000000u
                || dst + n >= 0xFE000000u || src + n >= 0xFE000000u) {
            uint32_t i;
            if (dst > src && dst < src + n)
                for (i = n; i-- > 0; ) MEM8(dst + i) = MEM8(src + i);
            else
                for (i = 0; i < n; i++) MEM8(dst + i) = MEM8(src + i);
        } else {
            memmove((void *)XBOX_PTR(dst), (const void *)XBOX_PTR(src), n);
        }
    }
    eax = dst;
    esp += 4;   /* ret (cdecl: the caller pops the arguments) */
}
