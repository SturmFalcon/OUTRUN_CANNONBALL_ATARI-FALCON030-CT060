/* cc060 : modele de cout 68060 (Falcon CT60 90 MHz) en greffon QEMU : appariement pOEP/sOEP, blocages d'adresse, caches 8 Ko 4 voies, ATC 64 entrees, tampon d'ecriture vers la ST.
   Unite : 1/2 cycle non ; tout en cycles. Phases : 0 hors mesure, 1 compose, 2 ecrit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <ctype.h>
#include <glib.h>
#include <qemu-plugin.h>
QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
typedef struct { uint32_t pc; uint32_t rd, wr, ad, inc; uint8_t mem, cls, br, dbra, imm; int cyc; uint8_t len, mv, stm; int fn; char m[12]; uint64_t n, cy; uint32_t cible; } I;   /* cls 0 = pOEP|sOEP, 1 = pOEP seulement, 2 = pOEP mais permet sOEP */
static uint32_t aC, aE, aD, aF; static int phase, actif, img, D0;
static double C_MISS = 14, C_PAGE = 4, C_ATC = 25, C_PUSH = 5, C_ST = 56, C_MISP = 7; static int lit_attend = 1, serie = 0; /* serie = 1 : chaque ecriture ST bloque le calcul */
static double cy, st_libre; static double file[4]; static int nf;   /* fin de chaque ecriture ST en attente */
static uint64_t nI, nMissR, nMissW, nPush, nAtc, nIM, nST, nPair, nMis; static double tST, tMiss, tStall, tAtc;
static I *prec; static int prec_paire; static uint32_t derpage = 0;
static GPtrArray *T; static GHashTable *H; static FILE *out, *fi;
/* fonctions */
static struct { uint32_t a; char n[40]; double c; uint64_t i, m; } F[4096]; static int nF;
static int fonc(uint32_t pc) { int l = 0, h = nF - 1; while (l < h) { int m = (l + h + 1) / 2; if (F[m].a <= pc) l = m; else h = m - 1; } return l; }
/* caches */
typedef struct { uint32_t t[128][4]; uint8_t d[128][4], v[128][4]; uint32_t u[128][4]; } K; static K DC, IC; static uint32_t hor;
static uint32_t at[16][4], au[16][4];
static int cherche(K *k, uint32_t a, int w, int *push) { int s = a >> 4 & 127, i, b = 0; uint32_t t = a >> 4; *push = 0;
	for (i = 0; i < 4; i++) if (k->v[s][i] && k->t[s][i] == t) { k->u[s][i] = ++hor; if (w) k->d[s][i] = 1; return 1; }
	for (i = 0; i < 4; i++) { if (!k->v[s][i]) { b = i; break; } if (k->u[s][i] < k->u[s][b]) b = i; }
	if (k->v[s][b] && k->d[s][b]) *push = 1; k->v[s][b] = 1; k->t[s][b] = t; k->d[s][b] = w; k->u[s][b] = ++hor; return 0; }
static int atc(uint32_t a) { uint32_t p = a >> 13; int s = p & 15, i, b = 0; for (i = 0; i < 4; i++) if (at[s][i] == p) { au[s][i] = ++hor; return 1; } for (i = 1; i < 4; i++) if (au[s][i] < au[s][b]) b = i; at[s][b] = p; au[s][b] = ++hor; return 0; }
static inline int estST(uint32_t a) { return a >= 0x50000000u && a < 0x51000000u; }
static double plg[24][3]; /* par region : manques */ static uint64_t reg[16][2]; static struct { uint32_t a, b; char n[16]; } R[16]; static int nR;
static void purge(void) { while (nf && file[0] <= cy) { memmove(file, file + 1, sizeof(double) * --nf); } }
static void vide(void) { if (nf) { if (file[nf - 1] > cy) { tST += file[nf - 1] - cy; cy = file[nf - 1]; } nf = 0; } }
static void cmem(unsigned c, qemu_plugin_meminfo_t mi, uint64_t va, void *u) { I *x = u; uint32_t a = (uint32_t)va; int sz = 1 << qemu_plugin_mem_size_shift(mi), w = qemu_plugin_mem_is_store(mi), p, r; double c0 = cy;
	if (!phase || !actif) return;
	if (estST(a) && w) { purge(); if (nf == 4) { tST += file[0] - cy; cy = file[0]; purge(); } { double d = nf ? file[nf - 1] : cy; if (d < cy) d = cy; file[nf++] = d + C_ST * (sz == 4 ? 1 : 0.55); if (serie) vide(); } nST++; F[x->fn].c += cy - c0; x->cy += cy - c0; return; }
	if (!strncmp(x->m, "move16", 6) && w) { int s_ = a >> 4 & 127, i_; if (!(a & 15)) { if (!atc(a)) { nAtc++; tAtc += C_ATC; cy += C_ATC; } cy += 16; for (i_ = 0; i_ < 4; i_++) if (DC.v[s_][i_] && DC.t[s_][i_] == a >> 4) DC.v[s_][i_] = 0; F[x->fn].c += cy - c0; x->cy += cy - c0; } return; }
	if (!atc(a)) { nAtc++; tAtc += C_ATC; cy += C_ATC; }
	{ uint32_t l; for (l = a >> 4; l <= (a + sz - 1) >> 4; l++) if (!cherche(&DC, l << 4, w, &p)) { double m; if (lit_attend) vide(); else if (nf) { purge(); if (nf) { double z = file[0]; if (z > cy) { tST += z - cy; cy = z; purge(); } } }
		m = C_MISS + ((l >> 8) != derpage ? C_PAGE : 0); derpage = l >> 8; if (p) { m += C_PUSH; nPush++; } cy += m; tMiss += m; if (w) nMissW++; else nMissR++; F[x->fn].m++; for (r = 0; r < nR; r++) if (a >= R[r].a && a < R[r].b) { reg[r][w]++; break; } } }
	if ((a & 3) && sz == 4) cy += 1;
	F[x->fn].c += cy - c0; x->cy += cy - c0; }
static uint32_t br_pc; static I *br_i;
static double comp[2]; static double dernier;
static void finimg(void) { fprintf(fi, "%d %.0f %.0f\n", img, comp[0], comp[1]); comp[0] = comp[1] = 0; }
static void cins(unsigned c, void *u) { I *x = u; double c0; int p; uint32_t pc = x->pc;
	if (pc == aD) actif = 1;
	if (pc == aC && actif) { phase = 1; dernier = cy; }
	if (pc == aE && phase == 1) { comp[0] += cy - dernier; dernier = cy; phase = 2; }
	if (!phase) return;
	if (phase == 2 && x->fn == fonc(aD) ) { }
	c0 = cy; purge();
	/* branche precedente : prise ou non */
	if (br_i) { int pris = pc != br_pc; if (br_i->br == 1) { /* Bcc : prediction 2 bits par adresse */
			uint8_t *b = (uint8_t *)&br_i->imm; int pred = *b >= 2; if (pred != pris) { cy += C_MISP; nMis++; F[br_i->fn].c += C_MISP; br_i->cy += C_MISP; } else if (pris) { cy -= 1; F[br_i->fn].c -= 1; br_i->cy -= 1; } if (pris && *b < 3) (*b)++; else if (!pris && *b) (*b)--; } br_i = 0; }
	if (!cherche(&IC, pc, 0, &p)) { cy += C_MISS + 4; nIM++; }
	{ int paire = 0;
	  if (prec && !prec_paire && x->cls == 0 && prec->cls != 1 && !(prec->mem && x->mem) && !(prec->wr & ((prec->mv || x->stm ? 0 : x->rd) | (x->wr & ~(prec->mv && !x->inc ? 0 : 0)) | x->ad) & ~(prec->mv && (x->rd & x->wr & prec->wr) ? prec->wr & ~x->ad : 0)) && !((prec->inc) & (x->rd | x->ad | x->wr)) && x->br == 0) paire = 1;
	  if (paire) { nPair++; prec_paire = 1; x->cy += 0; }
	  else { double d = x->cyc; if (prec && (prec->wr & ~prec->inc & x->ad)) d += 2; cy += d; prec_paire = 0; }
	  prec = x; }
	x->n++; nI++; F[x->fn].i++; F[x->fn].c += cy - c0; x->cy += cy - c0;
	if (x->br) { br_i = x; br_pc = pc + x->len; } }
static void cret(unsigned c, void *u) {}
/* analyse du texte (syntaxe MIT de QEMU) */
static int regn(const char *p, const char **q) { if (*p != '%') return -1; p++; if ((p[0] == 'd' || p[0] == 'a') && isdigit(p[1])) { *q = p + 2; return (p[0] == 'a' ? 8 : 0) + p[1] - '0'; } if (!strncmp(p, "sp", 2)) { *q = p + 2; return 15; } if (!strncmp(p, "fp", 2)) { *q = p + 2; return 14; } if (!strncmp(p, "pc", 2)) { *q = p + 2; return 16; } return -1; }
static int nsd; static void operande(const char *o, uint32_t *rd, uint32_t *ad, uint32_t *inc, int *ismem, int *isreg) { const char *q; int r; *ismem = 0; *isreg = -1; if (!o) { *rd = *ad = *inc = 0; return; } *rd = *ad = *inc = 0;
	if (*o == '#') return; r = regn(o, &q); if (r < 0) { *ismem = 1; return; }
	if (*q == '@') { *ismem = 1; if (r < 16) *ad |= 1u << r; q++; if (*q == '+' || *q == '-') *inc |= 1u << r; if (*q == '(') { const char *z = q; while ((z = strchr(z + 1, '%'))) { const char *y; int r2 = regn(z, &y); if (r2 >= 0 && r2 < 16) *ad |= 1u << r2; } } return; }
	*isreg = r; if (r < 16) *rd |= 1u << r; }
static void decode(I *x, const char *t) { char b[200], *m, *o, *o1 = 0, *o2 = 0; int prof = 0, i; uint32_t r1 = 0, a1 = 0, i1 = 0, r2 = 0, a2 = 0, i2 = 0; int m1 = 0, m2 = 0, g1 = -1, g2 = -1;
	strncpy(b, t, 199); b[199] = 0; m = b; while (isspace(*m)) m++; o = m; while (*o && !isspace(*o)) o++; if (*o) { *o++ = 0; while (isspace(*o)) o++; } strncpy(x->m, m, 11);
	if (*o) { o1 = o; for (i = 0; o[i]; i++) { if (o[i] == '(') prof++; if (o[i] == ')') prof--; if (o[i] == ',' && !prof) { o[i] = 0; o2 = o + i + 1; break; } } }
	x->cyc = 1; x->cls = 0;
#define ES(s) (!strncmp(m, s, strlen(s)))
	if (ES("movem")) { int n = 0; const char *p = strstr(t, "%"); (void)p; { const char *l = o1 && strchr(o1, '@') ? o2 : o1; if (l && *l != '#') { const char *z = l; int d = -1; while ((z = strchr(z, '%'))) { const char *q; int r = regn(z, &q); if (d >= 0) { int k; for (k = d; k <= r; k++) if (k != d || 1) n++; n--; d = -1; } else if (r >= 0) n++; if (*q == '-') d = r, z = q; else z = q; x->wr |= 0; } } if (n < 1) n = 2; } x->cls = 1; x->cyc = n; x->mem = 1; if (o1 && strchr(o1, '@')) { const char *z = o2; x->wr = 0xffff & 0; } return; }
	if (ES("db")) { const char *q; int r = o1 ? regn(o1, &q) : -1; x->br = 2; x->cls = 1; x->cyc = 1; if (r >= 0) x->rd = x->wr = 1u << r; return; }
	if (ES("bf")) { x->cls = 1; x->cyc = 7; if (o1) operande(o1, &r1, &a1, &i1, &m1, &g1); x->mem = m1; x->ad = a1; x->rd = r1; if (o2) { const char *q; int r = regn(o2, &q); if (r >= 0) x->wr = 1u << r; } return; }
	if (m[0] == 'b' && !ES("btst") && !ES("bset") && !ES("bclr") && !ES("bchg")) { if (ES("bsr")) { x->cls = 1; x->mem = 1; x->br = 2; return; } x->cls = 1; x->br = ES("bra") ? 2 : 1; x->cyc = ES("bra") ? 0 : 1; x->imm = 2; return; }
	if (ES("jsr") || ES("pea")) { operande(o1, &r1, &a1, &i1, &m1, &g1); x->ad = a1; x->cls = 1; x->mem = 1; x->cyc = 1; x->br = ES("jsr") ? 2 : 0; return; }
	if (ES("rts")) { x->cls = 1; x->cyc = 7; x->mem = 1; x->br = 2; return; }
	if (ES("jmp")) { operande(o1, &r1, &a1, &i1, &m1, &g1); x->ad = a1; x->cls = 1; x->cyc = 5; x->br = 2; return; }
	if (ES("link") || ES("unlk")) { x->cls = 1; x->cyc = 2; x->mem = 1; return; }
	if (o1) operande(o1, &r1, &a1, &i1, &m1, &g1); if (o2) operande(o2, &r2, &a2, &i2, &m2, &g2);
	if (ES("lea")) { x->ad = a1; if (g2 >= 0) x->wr = 1u << g2; x->mem = 0; if (o1 && strstr(o1, ",")) x->cls = 0; return; }
	x->ad = a1 | a2; x->inc = i1 | i2; x->mem = m1 + m2 ? 1 : 0; x->rd = r1; x->wr = x->inc;
	if (ES("moveq") || ES("movel") || ES("moveal")) { x->mv = g2 >= 0 && !m1; x->stm = m2 && g1 >= 0; }
	if (ES("moveq") || ES("move")) { if (g2 >= 0) x->wr |= 1u << g2; if (g2 >= 0 && (ES("moveb") || ES("movew")) && g2 < 8) x->rd |= 0; if (m1 && m2) { x->cls = 1; } return; }
	if (ES("cmpm")) { x->cls = 1; x->cyc = 1; return; }
	if (ES("cmp") || ES("tst") || ES("btst")) { x->rd |= r2; if (ES("btst")) x->cls = 1; return; }
	if (ES("clr")) { if (g1 >= 0) { x->rd = 0; x->wr = 1u << g1; } return; }
	if (ES("swap") || ES("ext") || ES("exg")) { x->cls = 1; if (g1 >= 0) x->wr |= 1u << g1; if (g2 >= 0) { x->rd |= r2; x->wr |= 1u << g2; } return; }
	if (ES("mul")) { x->cls = 1; x->cyc = 2; x->rd |= r2; x->wr |= r2; return; }
	if (ES("div")) { x->cls = 1; x->cyc = 38; x->rd |= r2; x->wr |= r2; return; }
	if (m[0] == 's' && !ES("sub")) { x->cls = 2; x->wr |= r1; x->rd = 0; return; }
	if (ES("neg") || ES("not")) { x->wr |= r1; return; }
	if (ES("ro")) x->cls = 0;
	if (o2) { x->rd |= r2; x->wr |= r2; if (m2 && (ES("btst") == 0)) x->cyc = 1; } else x->wr |= r1; }
static void ctb(qemu_plugin_id_t id, struct qemu_plugin_tb *tb) { size_t n = qemu_plugin_tb_n_insns(tb), i; for (i = 0; i < n; i++) { struct qemu_plugin_insn *q = qemu_plugin_tb_get_insn(tb, i); uint32_t pc = (uint32_t)qemu_plugin_insn_vaddr(q); I *x = g_hash_table_lookup(H, GUINT_TO_POINTER(pc));
		if (!x) { char *d = qemu_plugin_insn_disas(q); x = calloc(1, sizeof *x); x->pc = pc; x->len = qemu_plugin_insn_size(q); if (d && *d) decode(x, d); else { x->cls = 1; x->cyc = 1; nsd++; } g_free(d); x->fn = fonc(pc); g_hash_table_insert(H, GUINT_TO_POINTER(pc), x); }
		if (pc == aF) ;
		qemu_plugin_register_vcpu_insn_exec_cb(q, cins, QEMU_PLUGIN_CB_NO_REGS, x); qemu_plugin_register_vcpu_mem_cb(q, cmem, QEMU_PLUGIN_CB_NO_REGS, QEMU_PLUGIN_MEM_RW, x); } }
static int cf(const void *a, const void *b) { double x = F[*(int *)a].c, y = F[*(int *)b].c; return x < y ? 1 : x > y ? -1 : 0; }
static void fin(qemu_plugin_id_t id, void *p) { int o[4096], i; GHashTableIter it; gpointer k, v; double t = cy; int N = img;
	fprintf(out, "(%d sans texte) images %d : %.0f cycles/img = %.2f ms a 89,15 MHz | instr %.0f, appariees %.0f, IPC %.2f\n", nsd, N, t / N, t / N / 89150, (double)nI / N, (double)nPair / N, nI / t);
	fprintf(out, "par img : attente ST %.0f cy, manques D %.0f cy (lect %.0f, ecr %.0f, renvois %.0f), ATC %.0f (%.0f cy), manques I %.0f, mauvais sauts %.0f, longs ST %.0f\n", tST / N, tMiss / N, (double)nMissR / N, (double)nMissW / N, (double)nPush / N, (double)nAtc / N, tAtc / N, (double)nIM / N, (double)nMis / N, (double)nST / N);
	for (i = 0; i < nR; i++) fprintf(out, "  region %-8s manques lect %.0f ecr %.0f\n", R[i].n, (double)reg[i][0] / N, (double)reg[i][1] / N);
	for (i = 0; i < nF; i++) o[i] = i; qsort(o, nF, sizeof(int), cf); for (i = 0; i < 32 && F[o[i]].c > 0; i++) fprintf(out, "%6.1f%% %8.0f cy %8.0f instr %6.0f manques  %s\n", 100 * F[o[i]].c / t, F[o[i]].c / N, (double)F[o[i]].i / N, (double)F[o[i]].m / N, F[o[i]].n);
	{ FILE *a = fopen("adrcy.txt", "w"); g_hash_table_iter_init(&it, H); while (g_hash_table_iter_next(&it, &k, &v)) { I *x = v; if (x->n) fprintf(a, "%x %" PRIu64 " %" PRIu64 " %s\n", x->pc, x->n, x->cy, x->m); } fclose(a); }
	fclose(out); fclose(fi); }
static void cfin(unsigned c, void *u) { if (phase == 2) { comp[1] += cy - dernier; dernier = cy; phase = 0; if (actif) { finimg(); } } if (1) { prec = 0; br_i = 0; } }
int dummy;
/* sortie d'ecrit : signale par un appel a mes_img */
static uint32_t aM; 
static void cmark(unsigned c, void *u) { if (phase == 2) { vide(); comp[1] += cy - dernier; phase = 0; actif = 0; img++; finimg(); prec = 0; br_i = 0; } }
static void ctb2(qemu_plugin_id_t id, struct qemu_plugin_tb *tb) { if ((uint32_t)qemu_plugin_tb_vaddr(tb) == aM) qemu_plugin_register_vcpu_tb_exec_cb(tb, cmark, QEMU_PLUGIN_CB_NO_REGS, 0); ctb(id, tb); }
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t *info, int argc, char **argv) { int i; char l[300]; const char *sym = 0, *o = "cc.txt", *oi = "cci.txt";
	for (i = 0; i < argc; i++) { char *e = strchr(argv[i], '='); if (!e) continue; *e++ = 0; if (!strcmp(argv[i], "sym")) sym = e; else if (!strcmp(argv[i], "o")) o = e; else if (!strcmp(argv[i], "oi")) oi = e; else if (!strcmp(argv[i], "miss")) C_MISS = atof(e); else if (!strcmp(argv[i], "page")) C_PAGE = atof(e); else if (!strcmp(argv[i], "st")) C_ST = atof(e); else if (!strcmp(argv[i], "att")) lit_attend = atoi(e); else if (!strcmp(argv[i], "serie")) serie = atoi(e); else if (!strcmp(argv[i], "atc")) C_ATC = atof(e); else if (!strcmp(argv[i], "push")) C_PUSH = atof(e); }
	{ FILE *s = fopen(sym, "r"); while (s && fgets(l, sizeof l, s)) { unsigned a; char t, n[200]; if (sscanf(l, "%x %c %199s", &a, &t, n) == 3 && n[0] != '.' && nF < 4095 && (t == 't' || t == 'T')) { F[nF].a = a; strncpy(F[nF].n, n, 39); nF++; if (!strcmp(n, "m_compose")) aC = a; if (!strcmp(n, "m_c2p")) aE = a; if (!strcmp(n, "m_fin")) aM = a; if (!strcmp(n, "m_deb")) aD = a; } } }
	memset(at, 255, sizeof at); H = g_hash_table_new(g_direct_hash, g_direct_equal); out = fopen(o, "w"); fi = fopen(oi, "w"); (void)cfin; (void)cret; actif = 0;
	{ FILE *z = fopen("regions.txt", "r"); while (z && nR < 16 && fscanf(z, "%x %x %15s", &R[nR].a, &R[nR].b, R[nR].n) == 3) nR++; }
	qemu_plugin_register_vcpu_tb_trans_cb(id, ctb2); qemu_plugin_register_atexit_cb(id, fin, 0); return 0; }
