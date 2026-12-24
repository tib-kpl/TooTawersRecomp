// android_tools.cpp -- (Android) C++ helpers for the app: BC7 blocks decoded (the Ultra textures, on a chip with no
// BC7), and the GLOS69 pack made ready (tools/ultra_textures/ultra_build.h, as twotowers-setup ultra on a PC).
#include "../tools/ultra_textures/ultra_build.h"
#include <string>

extern "C" int tt_bc7_unpack(const void *block, void *rgba64)
{
    return bc7decomp::unpack_bc7(block, (bc7decomp::color_rgba *)rgba64) ? 1 : 0;
}

/* 1 when the GLOS69 pack is in the game's folder and not made ready yet */
extern "C" int tt_android_ultra_needed(const char *game)
{
    return ultra_build::needed(std::filesystem::u8path(game)) ? 1 : 0;
}
/* 1 when the GLOS69 pack folder is there at all */
extern "C" int tt_android_ultra_pack_there(const char *game)
{
    return !ultra_build::find_pack(std::filesystem::u8path(game)).empty();
}
/* makes it ready: progress(fraction, what) as it goes; 0 when done, else err gets the reason */
extern "C" int tt_android_ultra_build(const char *game, void (*progress)(double, const char *), char *err, int errn)
{
    std::string e;
    int r = ultra_build::build(std::filesystem::u8path(game), [&](double f, const std::string &what) { if (progress) progress(f, what.c_str()); }, e);
    if (r && err && errn > 0) snprintf(err, (size_t)errn, "%s", e.c_str());
    return r;
}

/* ---- (1.0) the game's files from the disc image: an .iso put in the app's folder, extracted into game_files ---- */
#include "../src/xiso_read.h"
#include <algorithm>
#include <cstdio>

static std::string tta_lower(std::string s) { for (auto &c : s) c = (char)tolower((unsigned char)c); return s; }

/* the first .iso in the app's folder (or in its game_files); 1 when found, its path in out */
extern "C" int tt_android_iso_find(const char *game, char *out, int n)
{
    std::error_code ec;
    for (const char *sub : {"", "game_files"}) {
        fs::path d = fs::u8path(game) / sub;
        for (auto &e : fs::directory_iterator(d, ec)) {
            if (!e.is_regular_file(ec)) continue;
            std::string ext = tta_lower(e.path().extension().string());
            if (ext == ".iso" || ext == ".xiso") { snprintf(out, (size_t)n, "%s", e.path().u8string().c_str()); return 1; }
        }
    }
    return 0;
}

/* extracts it into <game>/game_files (the retail disc of the build's region only, as twotowers-setup install). progress(fraction, file).
 * 0 when done, else err gets the reason */

/* ---- the disc image's checks and its extraction ----
 * extract(game, iso, ...): the disc image's files into <game>/game_files, through a temporary folder (game_files.part, renamed
 * when it is whole), after the checks: an Xbox disc image, a default.xbe that is this build's release (else the reason, with
 * what was found), free space for the files on the volume the game's folder is on. progress(fraction, file, bytes done, bytes
 * total); *cancel is looked at between blocks. 0 done; 1 failed (err says why); 2 cancelled; 3 not enough space.
 * fr: the messages in French. */
#include <sys/statvfs.h>
static const char *regionName(uint32_t r)
{
    if (r & 1) return "USA";
    if (r & 2) return "Japan";
    if (r & 4) return "Europe / Australia (PAL)";
    return "unknown";
}
static std::string sizeStr(uint64_t b)
{
    char t[40];
    if (b >= (1ull << 30)) snprintf(t, sizeof t, "%.1f GB", (double)b / (double)(1ull << 30));
    else snprintf(t, sizeof t, "%.0f MB", (double)b / (double)(1 << 20));
    return t;
}
/* what the default.xbe says it is: base address at +0x104, certificate address at +0x118; the certificate: title id +8,
 * game region +0xA0, version +0xAC */
static bool xbeInfo(const std::vector<uint8_t> &x, uint32_t &title, uint32_t &region, uint32_t &version)
{
    uint32_t base, cert;
    if (x.size() < 0x200 || memcmp(x.data(), "XBEH", 4) != 0) return false;
    memcpy(&base, &x[0x104], 4); memcpy(&cert, &x[0x118], 4);
    if (cert < base || cert - base + 0xB0 > x.size()) return false;
    cert -= base;
    memcpy(&title, &x[cert + 8], 4); memcpy(&region, &x[cert + 0xA0], 4); memcpy(&version, &x[cert + 0xAC], 4);
    return true;
}
extern "C" int tt_android_iso_extract(const char *game, const char *iso, void (*progress)(double, const char *, uint64_t, uint64_t),
                                      volatile int *cancel, int fr, char *err, int errn)
{
    std::vector<IsoFile> files;
    std::string e;
    auto L = [&](const char *en, const char *f) { return std::string(fr ? f : en); };
    auto fail = [&](const std::string &why, int code = 1) { if (err && errn > 0) snprintf(err, (size_t)errn, "%s", why.c_str()); return code; };
    if (!scanIso(fs::u8path(iso), files, e)) {
        if (e == "This is not an original Xbox disc image.") e = L("This file is not an original Xbox disc image (XISO / XDVDFS).", "Ce fichier n'est pas une image de disque Xbox (XISO / XDVDFS).");
        return fail(e);
    }
    auto xbe = std::find_if(files.begin(), files.end(), [](const IsoFile &f) { return tta_lower(f.path) == "default.xbe"; });
    if (xbe == files.end()) return fail(L("The disc image has no default.xbe: it is not a game disc.", "L'image n'a pas de default.xbe : ce n'est pas un disque de jeu."));
    std::ifstream in(fs::u8path(iso), std::ios::binary);
    {
        std::vector<uint8_t> xd(xbe->size);
        if (xbe->size > (16u << 20) || !readAt(in, xbe->offset, xd.data(), xd.size())) return fail(L("The disc image could not be read.", "L'image n'a pas pu être lue."));
        Sha256 s;
        s.add(xd.data(), xd.size());
        std::string h = s.hex();
        if (h != kXbeSha256) {
            uint32_t title = 0, region = 0, version = 0;
            char t[900];
            bool have = xbeInfo(xd, title, region, version);
            if (h == kXbeSha256Other)
                snprintf(t, sizeof t, fr ? "Ce disque est l'édition %s de The Two Towers. Cette version de l'application ne prend en charge que l'édition %s." :
                         "This disc is the %s edition of The Two Towers. This version of the app supports the %s edition only.", TT_REGION_OTHER, TT_REGION);
            else if (have)
                snprintf(t, sizeof t, fr ? "Ce disque n'est pas une version prise en charge : trouvé l'identifiant de titre %08X (région : %s, version %u, SHA-256 %.12s...), attendu 45410010 (édition %s, SHA-256 %.12s...)." :
                         "This disc is not a supported version: found title id %08X (region: %s, version %u, SHA-256 %.12s...), expected 45410010 (the %s edition, SHA-256 %.12s...).",
                         title, regionName(region), version, h.c_str(), TT_REGION, kXbeSha256);
            else
                snprintf(t, sizeof t, fr ? "Ce disque n'est pas une version prise en charge (default.xbe illisible, SHA-256 %.12s...)." : "This disc is not a supported version (its default.xbe is unreadable, SHA-256 %.12s...).", h.c_str());
            return fail(t);
        }
    }
    uint64_t total = 0, done = 0;
    for (auto &f : files) total += f.size;
    fs::path gdir = fs::u8path(game), out = gdir / "game_files", part = gdir / "game_files.part";
    std::error_code ec;
    fs::create_directories(gdir, ec);
    fs::remove_all(part, ec);
    {   /* the room: the files, and a little over */
        struct statvfs sv;
        uint64_t freeb = 0;
        if (statvfs(gdir.c_str(), &sv) == 0) freeb = (uint64_t)sv.f_bavail * (uint64_t)sv.f_frsize;
        if (freeb && freeb < total + (64ull << 20)) {
            char t[700];
            snprintf(t, sizeof t, fr ? "Pas assez de place : le jeu a besoin de %s et il reste %s sur ce stockage. Libérez de la place ou choisissez la carte SD dans \"Stockage du jeu\"." :
                     "Not enough free space: the game needs %s and this storage has %s left. Free some space, or choose the SD card in \"Game storage\".",
                     sizeStr(total).c_str(), sizeStr(freeb).c_str());
            return fail(t, 3);
        }
    }
    std::vector<char> buf(4 << 20);
    fs::create_directories(part, ec);
    auto undo = [&]() { fs::remove_all(part, ec); };
    for (auto &f : files) {
        fs::path dst = part / fs::u8path(f.path);
        if (f.dir) { fs::create_directories(dst, ec); continue; }
        fs::create_directories(dst.parent_path(), ec);
        std::ofstream o(dst, std::ios::binary | std::ios::trunc);
        if (!o) { undo(); return fail(L("Cannot write ", "Écriture impossible : ") + dst.u8string()); }
        uint64_t left = f.size, pos = f.offset;
        while (left) {
            size_t n = (size_t)std::min<uint64_t>(left, buf.size());
            if (cancel && *cancel) { o.close(); undo(); return 2; }
            if (!readAt(in, pos, buf.data(), n)) { undo(); return fail(L("The disc image could not be read: ", "L'image n'a pas pu être lue : ") + f.path); }
            o.write(buf.data(), (std::streamsize)n);
            if (!o) { undo(); return fail(L("Writing failed (is the storage full?): ", "Écriture impossible (stockage plein ?) : ") + f.path); }
            left -= n; pos += n; done += n;
            if (progress) progress(total ? (double)done / (double)total : 1.0, f.path.c_str(), done, total);
        }
    }
    /* whole: put in place (an empty game_files folder goes; one with something in it is kept aside) */
    bool hadOld = false;
    if (fs::exists(out, ec)) {
        if (fs::is_empty(out, ec)) fs::remove(out, ec);
        else { fs::remove_all(gdir / "game_files.old", ec); fs::rename(out, gdir / "game_files.old", ec); hadOld = true; }
    }
    fs::rename(part, out, ec);
    if (ec) { if (hadOld) fs::rename(gdir / "game_files.old", out, ec); undo(); return fail(L("The files could not be put in place: ", "Les fichiers n'ont pas pu être mis en place : ") + ec.message()); }
    if (hadOld) fs::remove_all(gdir / "game_files.old", ec);   /* (the new copy is whole and checked: the old one goes) */
    if (progress) progress(1.0, "", total, total);
    return 0;
}

/* the older entry: an .iso put in the app's folder; the same checks, in English, no cancelling */
extern "C" int tt_android_iso_install(const char *game, const char *iso, void (*progress)(double, const char *), char *err, int errn)
{
    static void (*s_prog)(double, const char *);
    s_prog = progress;
    return tt_android_iso_extract(game, iso, [](double f, const char *w, uint64_t, uint64_t) { if (s_prog) s_prog(f, w); }, nullptr, 0, err, errn) ? 1 : 0;
}

/* 1 when <game>/game_files holds the default.xbe this build accepts (its SHA-256 is read each start: 2 MB) */
extern "C" int tt_android_xbe_ok(const char *game)
{
    std::error_code ec;
    for (auto &e : fs::directory_iterator(fs::u8path(game) / "game_files", ec)) {
        if (tta_lower(e.path().filename().string()) != "default.xbe") continue;
        std::ifstream in(e.path(), std::ios::binary);
        std::vector<char> b(1 << 20);
        Sha256 s;
        while (in) { in.read(b.data(), (std::streamsize)b.size()); s.add((const uint8_t *)b.data(), (size_t)in.gcount()); }
        return s.hex() == kXbeSha256 ? 1 : 0;
    }
    return 0;
}
