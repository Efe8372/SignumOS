#pragma once
/*
 * SignumOS karakter kodlamasi
 *   0x20-0x7E : ASCII
 *   0x80-0xFF : Turkce harfler, CP857 (Turkce DOS) kod noktalariyla ayni.
 * Fontta (font.h) bulunan Turkce harfler asagidaki 12 tanedir; baska bir
 * 0x80+ kod bos (bosluk) cizilir.
 *
 * Adlandirma: <harf>_<isaret>_<UP=buyuk | LO=kucuk>
 */
#define CH_C_CED_UP       0x80   /* C-cedilla        (buyuk C, sedil) */
#define CH_U_UML_LO       0x81   /* u-umlaut         (kucuk u, iki nokta) */
#define CH_C_CED_LO       0x87   /* c-cedilla        (kucuk c, sedil) */
#define CH_I_DOTLESS_LO   0x8D   /* dotless i        (kucuk noktasiz i) */
#define CH_O_UML_LO       0x94   /* o-umlaut         (kucuk o) */
#define CH_I_DOT_UP       0x98   /* I-dot            (buyuk noktali I) */
#define CH_O_UML_UP       0x99   /* O-umlaut         (buyuk O) */
#define CH_U_UML_UP       0x9A   /* U-umlaut         (buyuk U) */
#define CH_S_CED_UP       0x9E   /* S-cedilla        (buyuk S) */
#define CH_S_CED_LO       0x9F   /* s-cedilla        (kucuk s) */
#define CH_G_BREVE_UP     0xA6   /* G-breve          (buyuk G) */
#define CH_G_BREVE_LO     0xA7   /* g-breve          (kucuk g) */
