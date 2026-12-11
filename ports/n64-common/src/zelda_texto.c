// PortsRoom: translated dialogue for Zelda N64 games (included by frontend.c with PORTSROOM_TEXTO).
//
// The translation is our own text (tools/gerar_texto.py turns <game>/traducao/*.json into a
// blob linked into the .exe). Nothing from the game is in it: at start-up we patch the
// player's own ROM in memory:
//  1. The blob's messages go at the end of the ROM, with a new entry in the ROM's file table
//     (dmadata) so the game can DMA them, at a virtual ROM address past every real file.
//  2. The font gets ã/õ/Ã/Õ: the game's font has no tilde vowels, so the (unused in
//     Portuguese) Ä/Ö/ä/ö glyphs get the tilde of Ñ/ñ instead of the dots. The patched font is
//     appended too and its dmadata entry pointed at it.
//  3. While the game runs, the message table in RDRAM (inside the "code" file) is switched
//     between the original pointers and ours, so "Idioma" in the menu changes the game text
//     live. Message lengths come from the next pointer, so ours are stored in table order.
//     The first entry is never touched: the game measures every message from its pointer.
// Per-game settings (game.h): GAME_TEXTO_TABLE (RDRAM address of the message table),
// GAME_TEXTO_MSG_VROM (virtual ROM start of the original message file), GAME_TEXTO_FONT_DMA
// (dmadata index of the font file), GAME_TEXTO_DMADATA (ROM offset of dmadata).

extern const unsigned char portsroom_texto[], portsroom_texto_end[];

static bool g_texto_ok;        // ROM patched, our table ready
static int g_texto_count;
static const uint8_t *g_texto_ids;   // count x u16 (big endian)
static uint32_t *g_texto_ptr;  // our segment pointers, table order
static uint32_t *g_texto_orig; // original pointers, read from RDRAM the first time
static bool g_texto_have_orig;

static uint32_t Be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void PutBe32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

// Yaz0 (the compression of retail Zelda ROM files).
static bool Yaz0Decode(const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_size) {
  if (src_size < 16 || memcmp(src, "Yaz0", 4) != 0) return false;
  size_t s = 16, d = 0;
  while (d < dst_size) {
    if (s >= src_size) return false;
    uint8_t code = src[s++];
    for (int bit = 0; bit < 8 && d < dst_size; bit++) {
      if (code & (0x80 >> bit)) {
        if (s >= src_size) return false;
        dst[d++] = src[s++];
      } else {
        if (s + 1 >= src_size) return false;
        uint8_t b1 = src[s], b2 = src[s + 1];
        s += 2;
        size_t dist = ((size_t)(b1 & 0xF) << 8 | b2) + 1, n = b1 >> 4;
        if (n == 0) { if (s >= src_size) return false; n = src[s++] + 0x12; } else n += 2;
        if (dist > d) return false;
        for (; n && d < dst_size; n--, d++) dst[d] = dst[d - dist];
      }
    }
  }
  return true;
}

// The CIC-6105 boot checksum (the game won't boot if the first MB changes without it).
static void FixCrc6105(uint8_t *rom) {
  uint32_t t1, t2, t3, t4, t5, t6;
  t1 = t2 = t3 = t4 = t5 = t6 = 0xDF26F436u;
  for (uint32_t i = 0x1000; i < 0x101000; i += 4) {
    uint32_t d = Be32(rom + i);
    if (t6 + d < t6) t4++;
    t6 += d;
    t3 ^= d;
    uint32_t r = (d & 0x1F) ? (d << (d & 0x1F)) | (d >> (32 - (d & 0x1F))) : d;
    t5 += r;
    t2 = t2 > d ? t2 ^ r : t2 ^ t6 ^ d;
    t1 += Be32(rom + 0x750 + (i & 0xFF)) ^ d;
  }
  PutBe32(rom + 0x10, t6 ^ t4 ^ t3);
  PutBe32(rom + 0x14, t5 ^ t2 ^ t1);
}

static void ToBigEndian(uint8_t *rom, size_t size) {
  uint32_t magic = Be32(rom);
  if (magic == 0x37804012u) {
    for (size_t i = 0; i + 1 < size; i += 2) { uint8_t t = rom[i]; rom[i] = rom[i + 1]; rom[i + 1] = t; }
  } else if (magic == 0x40123780u) {
    for (size_t i = 0; i + 3 < size; i += 4) {
      uint8_t a = rom[i], b = rom[i + 1];
      rom[i] = rom[i + 3]; rom[i + 1] = rom[i + 2]; rom[i + 2] = b; rom[i + 3] = a;
    }
  }
}

// 16x16 4-bit glyphs, one byte = two pixels (high nibble first).
static int GlyphPx(const uint8_t *g, int x, int y) { return (g[y * 8 + x / 2] >> ((x & 1) ? 0 : 4)) & 15; }
static void GlyphSet(uint8_t *g, int x, int y, int v) {
  uint8_t *b = &g[y * 8 + x / 2];
  *b = (x & 1) ? (uint8_t)((*b & 0xF0) | v) : (uint8_t)((*b & 0x0F) | v << 4);
}

static void AddTildes(uint8_t *font, size_t size) {
  // target char, char with the tilde, first and last row of the mark, x shift
  static const int kMap[4][5] = {
    { 0x83, 0x8D, 0, 2, 1 },  // Ä -> Ã (from Ñ)
    { 0x91, 0x8D, 0, 2, 1 },  // Ö -> Õ
    { 0x9A, 0xA4, 2, 4, 0 },  // ä -> ã (from ñ)
    { 0xA8, 0xA4, 2, 4, 0 },  // ö -> õ
  };
  for (int k = 0; k < 4; k++) {
    size_t t = (size_t)(kMap[k][0] - 0x20) * 128, s = (size_t)(kMap[k][1] - 0x20) * 128;
    if (t + 128 > size || s + 128 > size) return;
    for (int y = kMap[k][2]; y <= kMap[k][3]; y++)
      for (int x = 0; x < 16; x++) {
        int sx = x - kMap[k][4];
        GlyphSet(font + t, x, y, sx >= 0 && sx < 16 ? GlyphPx(font + s, sx, y) : 0);
      }
  }
}

static uint32_t AlignUp(uint32_t v, uint32_t a) { return (v + a - 1) & ~(a - 1); }

// Called after the ROM is loaded and before the core gets it. Leaves the ROM untouched on any
// mismatch (other game version, broken blob): the game then just runs in its own language.
static void TextoPatchRom(void) {
  const uint8_t *b = portsroom_texto, *e = portsroom_texto_end;
  if (e - b < 16 || memcmp(b, "PRTX0001", 8) != 0) return;
  uint32_t count = Be32(b + 8), data_size = Be32(b + 12);
  size_t ids_size = AlignUp(count * 2, 4), head = 16 + ids_size + count * 4;
  if (count == 0 || head + data_size > (size_t)(e - b)) return;

  ToBigEndian(g_rom, g_rom_size);
  uint8_t *dma = g_rom + GAME_TEXTO_DMADATA;
  if (g_rom_size < 0x101000 || Be32(dma) != 0 || Be32(dma + 4) != 0x1060) return;
  // Free slot: the terminator (all zeros) after the last entry; the next one must also fit.
  int n = 0;
  while (n < 4096 && Be32(dma + n * 16 + 4) != 0) n++;
  uint32_t dma_vrom = Be32(dma + 2 * 16), dma_vend = Be32(dma + 2 * 16 + 4);
  if ((uint32_t)(n + 2) * 16 > dma_vend - dma_vrom) return;
  uint32_t vrom_max = 0;
  for (int i = 0; i < n; i++) if (Be32(dma + i * 16 + 4) > vrom_max) vrom_max = Be32(dma + i * 16 + 4);

  // Font with tildes.
  const uint8_t *fe = dma + GAME_TEXTO_FONT_DMA * 16;
  uint32_t fvs = Be32(fe), fve = Be32(fe + 4), fps = Be32(fe + 8), fpe = Be32(fe + 12);
  uint32_t fsize = fve - fvs;
  if (fsize == 0 || fsize > 0x100000 || fps >= g_rom_size) return;
  uint8_t *font = (uint8_t *)malloc(fsize);
  bool ok = fpe == 0 ? (fps + fsize <= g_rom_size && (memcpy(font, g_rom + fps, fsize), true))
                     : (fpe <= g_rom_size && fpe > fps && Yaz0Decode(g_rom + fps, fpe - fps, font, fsize));
  if (!ok) { free(font); return; }
  AddTildes(font, fsize);

  uint32_t font_at = AlignUp((uint32_t)g_rom_size, 16);
  uint32_t text_at = AlignUp(font_at + fsize, 16);
  uint32_t new_size = AlignUp(text_at + data_size, 0x1000);
  uint8_t *rom = (uint8_t *)realloc(g_rom, new_size);
  if (!rom) { free(font); return; }
  g_rom = rom;
  dma = g_rom + GAME_TEXTO_DMADATA;
  memset(g_rom + g_rom_size, 0, new_size - g_rom_size);
  memcpy(g_rom + font_at, font, fsize);
  free(font);
  memcpy(g_rom + text_at, b + head, data_size);
  g_rom_size = new_size;

  uint8_t *fent = dma + GAME_TEXTO_FONT_DMA * 16;
  PutBe32(fent + 8, font_at);
  PutBe32(fent + 12, 0);
  uint32_t text_vrom = AlignUp(vrom_max, 0x10000) + 0x10000;
  uint8_t *ne = dma + n * 16;
  PutBe32(ne, text_vrom);
  PutBe32(ne + 4, text_vrom + data_size);
  PutBe32(ne + 8, text_at);
  PutBe32(ne + 12, 0);
  memset(ne + 16, 0, 16);
  FixCrc6105(g_rom);

  g_texto_count = (int)count;
  g_texto_ids = b + 16;
  g_texto_ptr = (uint32_t *)malloc(count * 4);
  g_texto_orig = (uint32_t *)calloc(count, 4);
  const uint8_t *offs = b + 16 + ids_size;
  for (uint32_t i = 0; i < count; i++)
    g_texto_ptr[i] = 0x08000000u + (text_vrom - GAME_TEXTO_MSG_VROM) + Be32(offs + i * 4);
  g_texto_ok = true;
}

// Every frame: point the game's message table at the language picked in the menu.
// The table only exists once the game's code is in RAM; ids are checked before touching it.
static void TextoApply(bool portuguese) {
  if (!g_texto_ok) return;
  uint32_t *ram = (uint32_t *)retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
  if (!ram) return;
  uint32_t base = (GAME_TEXTO_TABLE & 0x7FFFFFu) / 4;
  // Quick check of a few entries (first, middle, last): id in the high half of word 0.
  int probe[3] = { 0, g_texto_count / 2, g_texto_count - 1 };
  for (int k = 0; k < 3; k++) {
    int i = probe[k];
    uint16_t id = (uint16_t)(g_texto_ids[i * 2] << 8 | g_texto_ids[i * 2 + 1]);
    if ((ram[base + i * 2] >> 16) != id) return;
  }
  bool ours = ram[base + 3] == g_texto_ptr[1];
  if (!ours && !g_texto_have_orig) {
    for (int i = 0; i < g_texto_count; i++) g_texto_orig[i] = ram[base + i * 2 + 1];
    g_texto_have_orig = true;
  }
  if (portuguese && !ours) {
    for (int i = 1; i < g_texto_count; i++) ram[base + i * 2 + 1] = g_texto_ptr[i];
  } else if (!portuguese && ours && g_texto_have_orig) {
    for (int i = 1; i < g_texto_count; i++) ram[base + i * 2 + 1] = g_texto_orig[i];
  }
}
