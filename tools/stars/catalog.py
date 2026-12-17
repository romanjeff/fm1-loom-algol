# SPDX-License-Identifier: GPL-3.0-only
# The figures and positions below are from Stellarium (its team) and the HYG database (astronexus), both CC BY-SA 4.0
# (creativecommons.org/licenses/by-sa/4.0), changed as described here; see LICENSING.md.
"""The Stars generator's constellations: 27 stick figures, the data tools/stars/bake_catalog.py bakes into
app/seq/con_tables.c / .h.

CATALOG is an ordered list of (name, stars, lines). The index is the catalog number a saved project stores:
0..20 are the 21 constellations the firmware has always had, in the same order; 21..26 are new.

stars: _mk(ra_h, ra_m, ra_s, dec_sign, dec_d, dec_m, dec_s, mag) rows, the same arguments as Calc III's
       calc3/resources/constellation_catalog.py _mk without its midi column (the engine never used it).
       Each row's comment names the star and gives its Hipparcos (HIP) number.
lines: (i, j) pairs of star indices, the stick figure.

Sources (transcribed 2026-10-30):
  figures    Stellarium "modern" sky culture (IAU / Sky & Telescope figures), skycultures/modern/index.json,
             github.com/Stellarium/stellarium master; its polylines are split into unique pairs.
  positions  Hipparcos, J2000 equinox and epoch, and Hipparcos V magnitudes, via the HYG database v4.1
             (github.com/astronexus/HYG-Database, hyg/CURRENT/hygdata_v41.csv). RA rounded to 0.01 s, Dec to 0.1".
  spot check Yale Bright Star Catalogue, 5th ed. (BSC5), three stars per new constellation (see the Task 4 report).

Order within a figure: for 0..20, the stars Calc III had come first, in Calc III's order; the rest follow by
brightness. Calc III stars that the modern figure does not include are not kept: Sigma Sco and Lesath (Scorpius),
Epsilon Cru (Southern Cross), Alcyone (Taurus), Epsilon Lyr (Lyra), Xi Cyg (Cygnus).

One substitution: the modern Canis Major names HIP 33165 (HD 50896, EZ CMa, V 6.9, a Wolf-Rayet star) where the
Sky & Telescope figure (Stellarium's older western_SnT culture) and the older Stellarium western figure have
omicron1 CMa, HIP 33152 (V 3.89), 15' away; omicron1 is used.

Figures over 16 stars (Orion, Ursa Major, Gemini, Hercules, Sagittarius, Centaurus, Pisces): stars are dropped one
at a time, always the faintest whose removal leaves every remaining star on a line and does not split the figure into
more pieces; lines touching a dropped star go with it. (Keeping simply the 16 brightest would leave stars on no line,
Castor among them, and break the figures apart.)
"""
from collections import namedtuple

Star = namedtuple("Star", "ra_h ra_m ra_s dec_sign dec_d dec_m dec_s mag")


def _mk(ra_h, ra_m, ra_s, dec_sign, dec_d, dec_m, dec_s, mag):
    return Star(ra_h, ra_m, ra_s, dec_sign, dec_d, dec_m, dec_s, mag)


CATALOG = [
    ('Orion', [
        _mk( 5, 55, 10.30,  1,  7, 24, 25.4,  0.45),  # Betelgeuse (alpha Ori), HIP 27989
        _mk( 5, 14, 32.27, -1,  8, 12,  5.9,  0.18),  # Rigel (beta Ori), HIP 24436
        _mk( 5, 25,  7.86,  1,  6, 20, 58.9,  1.64),  # Bellatrix (gamma Ori), HIP 25336
        _mk( 5, 32,  0.40, -1,  0, 17, 56.7,  2.25),  # Mintaka (delta Ori), HIP 25930
        _mk( 5, 36, 12.81, -1,  1, 12,  6.9,  1.69),  # Alnilam (epsilon Ori), HIP 26311
        _mk( 5, 40, 45.53, -1,  1, 56, 33.3,  1.74),  # Alnitak (zeta Ori), HIP 26727
        _mk( 5, 47, 45.39, -1,  9, 40, 10.6,  2.07),  # Saiph (kappa Ori), HIP 27366
        _mk( 4, 49, 50.41,  1,  6, 57, 40.6,  3.19),  # Tabit (pi3 Ori), HIP 22449
        _mk( 5, 35,  8.28,  1,  9, 56,  3.0,  3.39),  # Meissa (lambda Ori), HIP 26207
        _mk( 4, 51, 12.36,  1,  5, 36, 18.4,  3.68),  # pi4 Ori, HIP 22549
        _mk( 4, 54, 15.09,  1,  2, 26, 26.4,  3.71),  # pi5 Ori, HIP 22797
        _mk( 6,  2, 23.00,  1,  9, 38, 50.2,  4.12),  # mu Ori, HIP 28614
        _mk( 4, 50, 36.72,  1,  8, 54,  0.6,  4.35),  # pi2 Ori, HIP 22509
        _mk( 5, 54, 22.99,  1, 20, 16, 34.2,  4.39),  # chi1 Ori, HIP 27913
        _mk( 6,  7, 34.32,  1, 14, 46,  6.5,  4.42),  # nu Ori, HIP 29038
        _mk( 4, 53, 22.77,  1,  2, 30, 29.6,  5.33),  # 5 Ori, HIP 22730
    ], [
        (0, 5), (0, 8), (0, 11), (1, 3), (1, 6), (2, 3), (2, 7), (2, 8),
        (3, 4), (4, 5), (5, 6), (7, 9), (7, 12), (9, 15), (10, 15), (11, 14),
        (13, 14),
    ]),
    ('Ursa Major', [
        _mk(11,  3, 43.76,  1, 61, 45,  3.7,  1.81),  # Dubhe (alpha UMa), HIP 54061
        _mk(11,  1, 50.44,  1, 56, 22, 56.7,  2.34),  # Merak (beta UMa), HIP 53910
        _mk(11, 53, 49.80,  1, 53, 41, 41.1,  2.41),  # Phecda (gamma UMa), HIP 58001
        _mk(12, 15, 25.51,  1, 57,  1, 57.4,  3.32),  # Megrez (delta UMa), HIP 59774
        _mk(12, 54,  1.70,  1, 55, 57, 35.4,  1.76),  # Alioth (epsilon UMa), HIP 62956
        _mk(13, 23, 55.49,  1, 54, 55, 31.3,  2.23),  # Mizar (zeta UMa), HIP 65378
        _mk(13, 47, 32.47,  1, 49, 18, 47.8,  1.85),  # Alkaid (eta UMa), HIP 67301
        _mk(11,  9, 39.82,  1, 44, 29, 54.6,  3.00),  # psi UMa, HIP 54539
        _mk(10, 22, 19.76,  1, 41, 29, 58.3,  3.06),  # Tania Australis (mu UMa), HIP 50801
        _mk( 8, 59, 12.58,  1, 48,  2, 30.6,  3.12),  # Talitha (iota UMa), HIP 44127
        _mk( 9, 32, 51.77,  1, 51, 40, 38.3,  3.17),  # theta UMa, HIP 46853
        _mk( 8, 30, 15.95,  1, 60, 43,  5.4,  3.35),  # Muscida (omicron UMa), HIP 41704
        _mk(10, 17,  5.83,  1, 42, 54, 51.7,  3.45),  # Tania Borealis (lambda UMa), HIP 50372
        _mk( 9, 31, 31.63,  1, 63,  3, 42.7,  3.65),  # 23 UMa, HIP 46733
        _mk(11, 46,  3.05,  1, 47, 46, 45.9,  3.69),  # Taiyangshou (chi UMa), HIP 57399
        _mk( 9, 52,  6.36,  1, 54,  3, 51.6,  4.55),  # phi UMa, HIP 48402
    ], [
        (0, 1), (0, 3), (0, 13), (1, 2), (1, 15), (2, 3), (2, 14), (3, 4),
        (4, 5), (5, 6), (7, 8), (7, 12), (7, 14), (9, 10), (10, 15), (11, 13),
    ]),
    ('Cassiopeia', [
        _mk( 0, 40, 30.42,  1, 56, 32, 14.4,  2.24),  # Schedar (alpha Cas), HIP 3179
        _mk( 0,  9, 10.39,  1, 59,  8, 59.2,  2.28),  # Caph (beta Cas), HIP 746
        _mk( 0, 56, 42.51,  1, 60, 43,  0.3,  2.15),  # Cih (gamma Cas), HIP 4427
        _mk( 1, 25, 48.78,  1, 60, 14,  7.0,  2.66),  # Ruchbah (delta Cas), HIP 6686
        _mk( 1, 54, 23.70,  1, 63, 40, 12.4,  3.35),  # Segin (epsilon Cas), HIP 8886
    ], [
        (0, 1), (0, 2), (2, 3), (3, 4),
    ]),
    ('Scorpius', [
        _mk(16, 29, 24.46, -1, 26, 25, 55.2,  1.06),  # Antares (alpha Sco), HIP 80763
        _mk(16,  5, 26.23, -1, 19, 48, 19.6,  2.56),  # Acrab (beta1 Sco), HIP 78820
        _mk(16,  0, 20.01, -1, 22, 37, 18.2,  2.29),  # Dschubba (delta Sco), HIP 78401
        _mk(15, 58, 51.11, -1, 26,  6, 50.8,  2.89),  # Fang (pi Sco), HIP 78265
        _mk(17, 33, 36.52, -1, 37,  6, 13.8,  1.62),  # Shaula (lambda Sco), HIP 85927
        _mk(17, 37, 19.13, -1, 42, 59, 52.2,  1.86),  # Sargas (theta Sco), HIP 86228
        _mk(16, 50,  9.89, -1, 34, 17, 35.6,  2.29),  # Larawag (epsilon Sco), HIP 82396
        _mk(17, 42, 29.28, -1, 39,  1, 47.9,  2.39),  # kappa Sco, HIP 86670
        _mk(16, 35, 52.95, -1, 28, 12, 57.7,  2.82),  # Paikauhale (tau Sco), HIP 81266
        _mk(17, 47, 35.08, -1, 40,  7, 37.2,  2.99),  # iota1 Sco, HIP 87073
        _mk(16, 51, 52.23, -1, 38,  2, 50.6,  3.00),  # Xamidimura (mu1 Sco), HIP 82514
        _mk(17, 12,  9.19, -1, 43, 14, 21.1,  3.32),  # eta Sco, HIP 84143
        _mk(16, 53, 59.73, -1, 42, 21, 43.3,  4.70),  # zeta1 Sco, HIP 82671
    ], [
        (0, 1), (0, 2), (0, 3), (0, 8), (4, 7), (5, 9), (5, 11), (6, 8),
        (6, 10), (7, 9), (10, 12), (11, 12),
    ]),
    ('Southern Cross', [
        _mk(12, 26, 35.92, -1, 63,  5, 56.7,  0.77),  # Acrux (alpha1 Cru), HIP 60718
        _mk(12, 47, 43.29, -1, 59, 41, 19.6,  1.25),  # Mimosa (beta Cru), HIP 62434
        _mk(12, 31,  9.94, -1, 57,  6, 47.6,  1.59),  # Gacrux (gamma Cru), HIP 61084
        _mk(12, 15,  8.74, -1, 58, 44, 56.1,  2.79),  # Imai (delta Cru), HIP 59747
    ], [
        (0, 2), (1, 3),
    ]),
    ('Leo', [
        _mk(10,  8, 22.32,  1, 11, 58,  1.9,  1.36),  # Regulus (alpha Leo), HIP 49669
        _mk(11, 49,  3.59,  1, 14, 34, 19.4,  2.14),  # Denebola (beta Leo), HIP 57632
        _mk(10, 19, 58.34,  1, 19, 50, 29.4,  2.01),  # Algieba (gamma1 Leo), HIP 50583
        _mk(11, 14,  6.50,  1, 20, 31, 25.4,  2.56),  # Zosma (delta Leo), HIP 54872
        _mk( 9, 45, 51.08,  1, 23, 46, 27.3,  2.97),  # Ras Elased Australis (epsilon Leo), HIP 47908
        _mk(11, 14, 14.41,  1, 15, 25, 46.5,  3.33),  # Chertan (theta Leo), HIP 54879
        _mk(10,  7, 19.95,  1, 16, 45, 45.6,  3.48),  # eta Leo, HIP 49583
        _mk(10, 16, 41.42,  1, 23, 25,  2.3,  3.43),  # Adhafera (zeta Leo), HIP 50335
        _mk( 9, 52, 45.83,  1, 26,  0, 25.0,  3.88),  # Rasalas (mu Leo), HIP 48455
    ], [
        (0, 5), (0, 6), (1, 3), (1, 5), (2, 3), (2, 6), (2, 7), (3, 5),
        (4, 8), (7, 8),
    ]),
    ('Gemini', [
        _mk( 7, 45, 19.00,  1, 28,  1, 34.3,  1.16),  # Pollux (beta Gem), HIP 37826
        _mk( 7, 34, 35.88,  1, 31, 53, 17.8,  1.58),  # Castor (alpha Gem), HIP 36850
        _mk( 6, 37, 42.70,  1, 16, 23, 57.3,  1.93),  # Alhena (gamma Gem), HIP 31681
        _mk( 6, 43, 55.93,  1, 25,  7, 52.0,  3.06),  # Mebsuta (epsilon Gem), HIP 32246
        _mk( 7, 20,  7.38,  1, 21, 58, 56.4,  3.50),  # Wasat (delta Gem), HIP 35550
        _mk( 7,  4,  6.53,  1, 20, 34, 13.1,  4.01),  # Mekbuda (zeta Gem), HIP 34088
        _mk( 6, 22, 57.62,  1, 22, 30, 48.9,  2.87),  # Tejat (mu Gem), HIP 30343
        _mk( 6, 14, 52.66,  1, 22, 30, 24.5,  3.31),  # Propus (eta Gem), HIP 29655
        _mk( 6, 45, 17.37,  1, 12, 53, 44.1,  3.35),  # Alzirr (xi Gem), HIP 32362
        _mk( 7, 44, 26.85,  1, 24, 23, 52.8,  3.57),  # kappa Gem, HIP 37740
        _mk( 7, 18,  5.58,  1, 16, 32, 25.4,  3.58),  # lambda Gem, HIP 35350
        _mk( 6, 52, 47.34,  1, 33, 57, 40.5,  3.60),  # theta Gem, HIP 33018
        _mk( 7, 25, 43.60,  1, 27, 47, 53.1,  3.78),  # iota Gem, HIP 36046
        _mk( 7, 35, 55.35,  1, 26, 53, 44.7,  4.06),  # upsilon Gem, HIP 36962
        _mk( 6, 28, 57.79,  1, 20, 12, 43.7,  4.13),  # nu Gem, HIP 30883
        _mk( 7, 11,  8.37,  1, 30, 14, 42.6,  4.41),  # tau Gem, HIP 34693
    ], [
        (0, 13), (1, 15), (2, 5), (3, 6), (3, 14), (3, 15), (4, 5), (4, 10),
        (4, 13), (6, 7), (8, 10), (9, 13), (11, 15), (12, 13), (12, 15),
    ]),
    ('Taurus', [
        _mk( 4, 35, 55.24,  1, 16, 30, 33.5,  0.87),  # Aldebaran (alpha Tau), HIP 21421
        _mk( 5, 26, 17.51,  1, 28, 36, 26.8,  1.65),  # Elnath (beta Tau), HIP 25428
        _mk( 5, 37, 38.69,  1, 21,  8, 33.2,  2.97),  # Tianguan (zeta Tau), HIP 26451
        _mk( 4,  0, 40.82,  1, 12, 29, 25.2,  3.41),  # lambda Tau, HIP 18724
        _mk( 4, 28, 39.74,  1, 15, 52, 15.2,  3.40),  # Chamukuy (theta2 Tau), HIP 20894
        _mk( 4, 28, 36.99,  1, 19, 10, 49.6,  3.53),  # Ain (epsilon Tau), HIP 20889
        _mk( 3, 24, 48.79,  1,  9,  1, 43.9,  3.61),  # omicron Tau, HIP 15900
        _mk( 3, 49,  9.74,  1, 24,  3, 12.3,  3.62),  # Atlas (27 Tau), HIP 17847
        _mk( 4, 19, 47.60,  1, 15, 37, 39.5,  3.65),  # Prima Hyadum (gamma Tau), HIP 20205
        _mk( 4, 22, 56.09,  1, 17, 32, 33.1,  3.77),  # Secunda Hyadum (delta1 Tau), HIP 20455
        _mk( 4, 42, 14.70,  1, 22, 57, 24.9,  4.27),  # tau Tau, HIP 21881
        _mk( 4, 25, 29.38,  1, 17, 55, 40.5,  4.30),  # delta3 Tau, HIP 20648
    ], [
        (0, 2), (0, 4), (0, 5), (1, 10), (3, 6), (3, 8), (4, 8), (5, 10),
        (5, 11), (7, 9), (8, 9), (9, 11),
    ]),
    ('Perseus', [
        _mk( 3, 24, 19.36,  1, 49, 51, 40.2,  1.79),  # Mirfak (alpha Per), HIP 15863
        _mk( 3,  8, 10.13,  1, 40, 57, 20.3,  2.09),  # Algol (beta Per), HIP 14576
        _mk( 3, 54,  7.92,  1, 31, 53,  1.1,  2.84),  # zeta Per, HIP 18246
        _mk( 3, 57, 51.23,  1, 40,  0, 36.8,  2.90),  # epsilon Per, HIP 18532
        _mk( 3, 42, 55.50,  1, 47, 47, 15.2,  3.01),  # delta Per, HIP 17358
        _mk( 3,  5, 10.57,  1, 38, 50, 25.0,  3.32),  # rho Per, HIP 14354
        _mk( 3,  4, 47.79,  1, 53, 30, 23.2,  2.91),  # gamma Per, HIP 14328
        _mk( 2, 50, 41.80,  1, 55, 53, 43.8,  3.77),  # Miram (eta Per), HIP 13268
        _mk( 3, 44, 19.13,  1, 32, 17, 17.7,  3.84),  # Atik (omicron Per), HIP 17448
        _mk( 3, 58, 57.90,  1, 35, 47, 27.7,  3.98),  # Menkib (xi Per), HIP 18614
        _mk( 2, 50, 35.03,  1, 38, 19,  7.1,  4.22),  # 16 Per, HIP 13254
    ], [
        (0, 1), (0, 4), (0, 6), (1, 5), (2, 8), (2, 9), (3, 4), (3, 9),
        (5, 10), (6, 7),
    ]),
    ('Andromeda', [
        _mk( 0,  8, 23.25,  1, 29,  5, 25.6,  2.07),  # Alpheratz (alpha And), HIP 677
        _mk( 1,  9, 43.90,  1, 35, 37, 14.0,  2.07),  # Mirach (beta And), HIP 5447
        _mk( 2,  3, 53.94,  1, 42, 19, 47.0,  2.10),  # Almach (gamma1 And), HIP 9640
        _mk( 0, 39, 19.66,  1, 30, 51, 39.7,  3.27),  # delta And, HIP 3092
        _mk( 0, 56, 45.19,  1, 38, 29, 57.6,  3.86),  # mu And, HIP 4436
        _mk( 0, 49, 48.84,  1, 41,  4, 44.1,  4.53),  # nu And, HIP 3881
    ], [
        (0, 3), (1, 2), (1, 3), (1, 4), (4, 5),
    ]),
    ('Lyra', [
        _mk(18, 36, 56.30,  1, 38, 47,  1.3,  0.03),  # Vega (alpha Lyr), HIP 91262
        _mk(18, 50,  4.79,  1, 33, 21, 45.6,  3.52),  # Sheliak (beta Lyr), HIP 92420
        _mk(18, 58, 56.62,  1, 32, 41, 22.4,  3.25),  # Sulafat (gamma Lyr), HIP 93194
        _mk(18, 54, 30.28,  1, 36, 53, 55.0,  4.22),  # delta2 Lyr, HIP 92791
        _mk(18, 44, 46.35,  1, 37, 36, 18.4,  4.34),  # zeta1 Lyr, HIP 91971
    ], [
        (0, 4), (1, 2), (1, 4), (2, 3), (3, 4),
    ]),
    ('Cygnus', [
        _mk(20, 41, 25.92,  1, 45, 16, 49.2,  1.25),  # Deneb (alpha Cyg), HIP 102098
        _mk(20, 22, 13.70,  1, 40, 15, 24.0,  2.23),  # Sadr (gamma Cyg), HIP 100453
        _mk(20, 46, 12.64,  1, 33, 58, 12.9,  2.48),  # Aljanah (epsilon Cyg), HIP 102488
        _mk(19, 44, 58.47,  1, 45,  7, 50.9,  2.86),  # Fawaris (delta Cyg), HIP 97165
        _mk(19, 30, 43.28,  1, 27, 57, 34.9,  3.05),  # Albireo (beta1 Cyg), HIP 95947
        _mk(21, 12, 56.19,  1, 30, 13, 36.9,  3.21),  # zeta Cyg, HIP 104732
        _mk(19, 29, 42.35,  1, 51, 43, 47.2,  3.76),  # iota2 Cyg, HIP 95853
        _mk(19, 17,  6.14,  1, 53, 22,  6.5,  3.80),  # kappa Cyg, HIP 94779
        _mk(19, 56, 18.38,  1, 35,  5,  0.3,  3.89),  # eta Cyg, HIP 98110
        _mk(21, 44,  8.56,  1, 28, 44, 33.5,  4.49),  # mu1 Cyg, HIP 107310
    ], [
        (0, 1), (1, 2), (1, 3), (1, 8), (2, 5), (3, 6), (4, 8), (5, 9),
        (6, 7),
    ]),
    ('Aquila', [
        _mk(19, 50, 47.00,  1,  8, 52,  6.0,  0.76),  # Altair (alpha Aql), HIP 97649
        _mk(19, 46, 15.58,  1, 10, 36, 47.7,  2.72),  # Tarazed (gamma Aql), HIP 97278
        _mk(19, 55, 18.79,  1,  6, 24, 24.3,  3.71),  # Alshain (beta Aql), HIP 98036
        _mk(19, 25, 29.90,  1,  3,  6, 53.2,  3.36),  # delta Aql, HIP 95501
        _mk(19,  6, 14.94, -1,  4, 52, 57.2,  3.43),  # lambda Aql, HIP 93805
        _mk(19,  5, 24.61,  1, 13, 51, 48.5,  2.99),  # Okab (zeta Aql), HIP 93747
        _mk(20, 11, 18.29, -1,  0, 49, 17.3,  3.24),  # theta Aql, HIP 99473
        _mk(19, 52, 28.37,  1,  1,  0, 20.4,  3.87),  # eta Aql, HIP 97804
        _mk(18, 59, 37.36,  1, 15,  4,  5.9,  4.02),  # epsilon Aql, HIP 93244
    ], [
        (0, 1), (0, 2), (0, 3), (3, 4), (3, 5), (3, 7), (5, 8), (6, 7),
    ]),
    ('Corona Borealis', [
        _mk(15, 34, 41.26,  1, 26, 42, 52.9,  2.22),  # Alphecca (alpha CrB), HIP 76267
        _mk(15, 27, 49.74,  1, 29,  6, 20.5,  3.66),  # Nusakan (beta CrB), HIP 75695
        _mk(15, 42, 44.57,  1, 26, 17, 44.3,  3.81),  # gamma CrB, HIP 76952
        _mk(15, 57, 35.26,  1, 26, 52, 40.4,  4.14),  # epsilon CrB, HIP 78159
        _mk(15, 49, 35.65,  1, 26,  4,  6.2,  4.59),  # delta CrB, HIP 77512
        _mk(16,  1, 26.57,  1, 29, 51,  3.8,  4.98),  # iota CrB, HIP 78493
        _mk(15, 32, 55.78,  1, 31, 21, 32.9,  4.14),  # theta CrB, HIP 76127
    ], [
        (0, 1), (0, 2), (1, 6), (2, 4), (3, 4), (3, 5),
    ]),
    ('Hercules', [
        _mk(16, 30, 13.20,  1, 21, 29, 22.6,  2.78),  # Kornephoros (beta Her), HIP 80816
        _mk(16, 41, 17.21,  1, 31, 36,  9.8,  2.81),  # zeta Her, HIP 81693
        _mk(17, 15,  2.84,  1, 36, 48, 33.0,  3.16),  # pi Her, HIP 84380
        _mk(16, 42, 53.76,  1, 38, 55, 20.1,  3.48),  # eta Her, HIP 81833
        _mk(17,  0, 17.38,  1, 30, 55, 35.1,  3.92),  # epsilon Her, HIP 83207
        _mk(17, 39, 27.89,  1, 46,  0, 22.8,  3.82),  # iota Her, HIP 86414
        _mk(17, 15,  1.91,  1, 24, 50, 21.1,  3.12),  # Sarin (delta Her), HIP 84379
        _mk(17, 46, 27.55,  1, 27, 43, 14.4,  3.42),  # mu Her, HIP 86974
        _mk(17, 57, 45.88,  1, 29, 14, 52.4,  3.70),  # xi Her, HIP 87933
        _mk(16, 21, 55.22,  1, 19,  9, 11.3,  3.74),  # gamma Her, HIP 80170
        _mk(18,  7, 32.55,  1, 28, 45, 45.0,  3.84),  # omicron Her, HIP 88794
        _mk(17, 56, 15.18,  1, 37, 15,  1.9,  3.86),  # theta Her, HIP 87808
        _mk(17, 23, 40.95,  1, 37,  8, 45.4,  4.15),  # rho Her, HIP 85112
        _mk(16, 34,  6.18,  1, 42, 26, 13.3,  4.20),  # sigma Her, HIP 81126
        _mk(17, 30, 44.31,  1, 26,  6, 38.3,  4.41),  # Maasym (lambda Her), HIP 85693
        _mk(17, 17, 40.26,  1, 37, 17, 29.4,  4.64),  # 69 Her, HIP 84606
    ], [
        (0, 1), (0, 9), (1, 3), (1, 4), (2, 3), (2, 4), (2, 15), (3, 13),
        (4, 14), (5, 11), (6, 14), (7, 8), (7, 14), (8, 10), (11, 12), (12, 15),
    ]),
    ('Draco', [
        _mk(17, 56, 36.37,  1, 51, 29, 20.0,  2.24),  # Eltanin (gamma Dra), HIP 87833
        _mk(17, 30, 25.97,  1, 52, 18,  5.0,  2.79),  # Rastaban (beta Dra), HIP 85670
        _mk(16, 23, 59.50,  1, 61, 30, 51.2,  2.73),  # Athebyne (eta Dra), HIP 80331
        _mk(17,  8, 47.21,  1, 65, 42, 52.9,  3.17),  # Aldhibah (zeta Dra), HIP 83895
        _mk(19, 12, 33.21,  1, 67, 39, 41.5,  3.07),  # Altais (delta Dra), HIP 94376
        _mk(15, 24, 55.78,  1, 58, 57, 57.8,  3.29),  # Edasich (iota Dra), HIP 75458
        _mk(14,  4, 23.39,  1, 64, 22, 33.1,  3.67),  # Thuban (alpha Dra), HIP 68756
        _mk(18, 21,  2.65,  1, 72, 43, 58.2,  3.55),  # chi Dra, HIP 89937
        _mk(17, 53, 31.68,  1, 56, 52, 21.5,  3.73),  # Grumium (xi Dra), HIP 87585
        _mk(11, 31, 24.27,  1, 69, 19, 51.9,  3.82),  # Giausar (lambda Dra), HIP 56211
        _mk(19, 48, 10.26,  1, 70, 16,  4.5,  3.84),  # epsilon Dra, HIP 97433
        _mk(12, 33, 29.01,  1, 69, 47, 17.7,  3.85),  # kappa Dra, HIP 61281
        _mk(16,  1, 53.52,  1, 58, 33, 54.9,  4.01),  # theta Dra, HIP 78527
        _mk(19, 15, 33.22,  1, 73, 21, 19.7,  4.45),  # tau Dra, HIP 94648
        _mk(17, 32, 15.96,  1, 55, 10, 22.6,  4.86),  # nu2 Dra, HIP 85829
    ], [
        (0, 1), (0, 8), (1, 14), (2, 3), (2, 12), (3, 7), (4, 8), (4, 10),
        (5, 6), (5, 12), (6, 11), (7, 13), (8, 14), (9, 11), (10, 13),
    ]),
    ('Ursa Minor', [
        _mk( 2, 31, 47.10,  1, 89, 15, 50.8,  1.97),  # Polaris (alpha UMi), HIP 11767
        _mk(14, 50, 42.38,  1, 74,  9, 19.8,  2.07),  # Kochab (beta UMi), HIP 72607
        _mk(15, 20, 43.74,  1, 71, 50,  2.5,  3.00),  # Pherkad (gamma UMi), HIP 75097
        _mk(17, 32, 12.90,  1, 86, 35, 11.3,  4.35),  # Yildun (delta UMi), HIP 85822
        _mk(16, 45, 58.17,  1, 82,  2, 14.1,  4.21),  # epsilon UMi, HIP 82080
        _mk(15, 44,  3.48,  1, 77, 47, 40.2,  4.29),  # zeta UMi, HIP 77055
        _mk(16, 17, 30.45,  1, 75, 45, 19.2,  4.95),  # eta UMi, HIP 79822
    ], [
        (0, 3), (1, 2), (1, 5), (2, 6), (3, 4), (4, 5), (5, 6),
    ]),
    ('Sagittarius', [
        _mk(18, 24, 10.32, -1, 34, 23,  4.6,  1.79),  # Kaus Australis (epsilon Sgr), HIP 90185
        _mk(18, 55, 15.92, -1, 26, 17, 48.2,  2.05),  # Nunki (sigma Sgr), HIP 92855
        _mk(19,  2, 36.72, -1, 29, 52, 48.4,  2.60),  # Ascella (zeta Sgr), HIP 93506
        _mk(18, 20, 59.64, -1, 29, 49, 41.2,  2.72),  # Kaus Media (delta Sgr), HIP 89931
        _mk(18, 27, 58.24, -1, 25, 25, 18.1,  2.82),  # Kaus Borealis (lambda Sgr), HIP 90496
        _mk(18, 45, 39.38, -1, 26, 59, 26.8,  3.17),  # phi Sgr, HIP 92041
        _mk(19,  6, 56.41, -1, 27, 40, 13.5,  3.32),  # tau Sgr, HIP 93864
        _mk(18,  5, 48.49, -1, 30, 25, 26.7,  2.98),  # Alnasl (gamma2 Sgr), HIP 88635
        _mk(18, 17, 37.65, -1, 36, 45, 42.1,  3.10),  # eta Sgr, HIP 89642
        _mk(18, 57, 43.80, -1, 21,  6, 24.0,  3.52),  # xi2 Sgr, HIP 93085
        _mk(19,  4, 40.98, -1, 21, 44, 29.4,  3.76),  # omicron Sgr, HIP 93683
        _mk(18, 13, 45.81, -1, 21,  3, 31.8,  3.84),  # Polis (mu Sgr), HIP 89341
        _mk(19, 21, 40.36, -1, 17, 50, 49.9,  3.92),  # rho1 Sgr, HIP 95168
        _mk(20,  2, 39.48, -1, 27, 42, 35.4,  4.43),  # 62 Sgr, HIP 98688
        _mk(19, 17, 38.08, -1, 18, 57, 10.5,  4.88),  # 43 Sgr, HIP 94820
        _mk(19, 36,  1.65, -1, 24, 43,  8.7,  5.64),  # 51 Sgr, HIP 96406
    ], [
        (0, 2), (0, 3), (0, 7), (0, 8), (1, 5), (1, 6), (1, 9), (2, 5),
        (2, 6), (3, 4), (3, 5), (3, 7), (4, 5), (4, 11), (6, 15), (9, 10),
        (10, 14), (12, 14), (13, 15),
    ]),
    ('Aquarius', [
        _mk(21, 31, 33.54, -1,  5, 34, 16.2,  2.90),  # Sadalsuud (beta Aqr), HIP 106278
        _mk(22,  5, 47.04, -1,  0, 19, 11.5,  2.95),  # Sadalmelik (alpha Aqr), HIP 109074
        _mk(22, 54, 39.01, -1, 15, 49, 15.0,  3.27),  # Skat (delta Aqr), HIP 113136
        _mk(20, 47, 40.55, -1,  9, 29, 44.8,  3.78),  # Albali (epsilon Aqr), HIP 102618
        _mk(22, 35, 21.38, -1,  0,  7,  3.0,  4.04),  # eta Aqr, HIP 111497
        _mk(22, 28, 49.91, -1,  0,  1, 11.9,  3.65),  # zeta1 Aqr, HIP 110960
        _mk(23,  9, 26.79, -1, 21, 10, 20.7,  3.68),  # 88 Aqr, HIP 114341
        _mk(22, 52, 36.88, -1,  7, 34, 46.6,  3.73),  # lambda Aqr, HIP 112961
        _mk(22, 21, 39.38, -1,  1, 23, 14.4,  3.86),  # Sadachbia (gamma Aqr), HIP 110395
        _mk(23, 22, 58.23, -1, 20,  6,  2.1,  3.96),  # 98 Aqr, HIP 115438
        _mk(22, 49, 35.50, -1, 13, 35, 33.5,  4.05),  # tau2 Aqr, HIP 112716
        _mk(22, 16, 50.03, -1,  7, 46, 59.8,  4.17),  # Ancha (theta Aqr), HIP 110003
        _mk(23, 15, 53.49, -1,  9,  5, 15.9,  4.24),  # psi1 Aqr, HIP 114855
        _mk(22,  6, 26.23, -1, 13, 52, 10.8,  4.29),  # iota Aqr, HIP 109139
        _mk(22, 30, 38.82, -1, 10, 40, 40.6,  4.82),  # sigma Aqr, HIP 111123
    ], [
        (0, 1), (0, 3), (1, 8), (1, 11), (2, 6), (2, 10), (4, 5), (4, 7),
        (5, 8), (7, 12), (9, 12), (10, 14), (11, 13), (11, 14),
    ]),
    ('Centaurus', [
        _mk(14, 39, 38.75, -1, 60, 50,  2.3, -0.01),  # Rigil Kentaurus (alpha1 Cen), HIP 71683
        _mk(14,  3, 49.42, -1, 60, 22, 22.9,  0.61),  # Hadar (beta Cen), HIP 68702
        _mk(12, 41, 31.10, -1, 48, 57, 35.6,  2.20),  # gamma Cen, HIP 61932
        _mk(13, 39, 53.27, -1, 53, 27, 59.0,  2.29),  # epsilon Cen, HIP 66657
        _mk(14, 35, 30.43, -1, 42,  9, 28.2,  2.33),  # eta Cen, HIP 71352
        _mk(14,  6, 41.02, -1, 36, 22, 11.8,  2.06),  # Menkent (theta Cen), HIP 68933
        _mk(12,  8, 21.52, -1, 50, 43, 20.7,  2.58),  # delta Cen, HIP 59196
        _mk(13, 55, 32.40, -1, 47, 17, 18.1,  2.55),  # zeta Cen, HIP 68002
        _mk(13, 20, 35.87, -1, 36, 42, 44.3,  2.75),  # iota Cen, HIP 65109
        _mk(11, 35, 46.91, -1, 63,  1, 11.4,  3.11),  # lambda Cen, HIP 56561
        _mk(13, 49, 30.28, -1, 41, 41, 15.8,  3.41),  # nu Cen, HIP 67464
        _mk(13, 49, 36.99, -1, 42, 28, 25.4,  3.47),  # mu Cen, HIP 67472
        _mk(13, 58, 40.75, -1, 44, 48, 12.9,  3.87),  # upsilon1 Cen, HIP 68282
        _mk(13, 31,  2.66, -1, 39, 24, 26.3,  3.90),  # HD 117440, HIP 65936
        _mk(12, 28,  2.39, -1, 50, 13, 50.3,  3.91),  # sigma Cen, HIP 60823
        _mk(11, 34, 45.68, -1, 54, 15, 50.7,  4.62),  # HD 100673, HIP 56480
    ], [
        (0, 1), (1, 3), (2, 7), (2, 14), (3, 7), (4, 11), (5, 10), (6, 14),
        (6, 15), (7, 12), (8, 13), (9, 15), (10, 11), (10, 13), (11, 12),
    ]),
    ('Canis Major', [
        _mk( 6, 45,  8.93, -1, 16, 42, 58.0, -1.44),  # Sirius (alpha CMa), HIP 32349
        _mk( 6, 58, 37.55, -1, 28, 58, 19.5,  1.50),  # Adhara (epsilon CMa), HIP 33579
        _mk( 7,  8, 23.49, -1, 26, 23, 35.5,  1.83),  # Wezen (delta CMa), HIP 34444
        _mk( 6, 22, 41.98, -1, 17, 57, 21.3,  1.98),  # Mirzam (beta CMa), HIP 30324
        _mk( 7, 24,  5.70, -1, 29, 18, 11.2,  2.45),  # Aludra (eta CMa), HIP 35904
        _mk( 7,  3,  1.47, -1, 23, 49, 59.8,  3.02),  # omicron2 CMa, HIP 33977
        _mk( 6, 36, 41.04, -1, 19, 15, 21.2,  3.95),  # nu2 CMa, HIP 31592
        _mk( 6, 20, 18.79, -1, 30,  3, 48.1,  3.02),  # Furud (zeta CMa), HIP 30122
        _mk( 7,  1, 43.15, -1, 27, 56,  5.4,  3.49),  # Nganurganity (sigma CMa), HIP 33856
        _mk( 6, 49, 50.46, -1, 32, 30, 30.5,  3.50),  # kappa CMa, HIP 32759
        _mk( 6, 54,  7.95, -1, 24, 11,  3.2,  3.89),  # omicron1 CMa, HIP 33152
        _mk( 7, 14, 48.66, -1, 26, 46, 21.6,  4.01),  # omega CMa, HIP 35037
        _mk( 6, 54, 11.40, -1, 12,  2, 19.1,  4.08),  # theta CMa, HIP 33160
        _mk( 7,  3, 45.49, -1, 15, 37, 59.8,  4.11),  # Muliphein (gamma CMa), HIP 34045
        _mk( 6, 56,  8.22, -1, 17,  3, 15.3,  4.36),  # iota CMa, HIP 33347
        _mk( 6, 35,  3.39, -1, 22, 57, 53.3,  4.54),  # xi2 CMa, HIP 31416
    ], [
        (0, 5), (0, 6), (0, 14), (1, 7), (1, 8), (1, 9), (2, 5), (2, 8),
        (2, 11), (3, 6), (4, 11), (6, 10), (6, 15), (8, 10), (12, 13), (12, 14),
        (13, 14),
    ]),
    ('Aries', [
        _mk( 2,  7, 10.40,  1, 23, 27, 44.7,  2.01),  # Hamal (alpha Ari), HIP 9884
        _mk( 1, 54, 38.40,  1, 20, 48, 28.9,  2.64),  # Sheratan (beta Ari), HIP 8903
        _mk( 2, 49, 59.03,  1, 27, 15, 37.8,  3.61),  # Bharani (41 Ari), HIP 13209
        _mk( 1, 53, 31.81,  1, 19, 17, 37.9,  3.88),  # Mesarthim (gamma2 Ari), HIP 8832
    ], [
        (0, 1), (0, 2), (1, 3),
    ]),
    ('Cancer', [
        _mk( 8, 16, 30.92,  1,  9, 11,  8.0,  3.53),  # Tarf (beta Cnc), HIP 40526
        _mk( 8, 44, 41.10,  1, 18,  9, 15.5,  3.94),  # Asellus Australis (delta Cnc), HIP 42911
        _mk( 8, 46, 41.82,  1, 28, 45, 35.6,  4.03),  # iota Cnc, HIP 43103
        _mk( 8, 58, 29.22,  1, 11, 51, 27.7,  4.26),  # Acubens (alpha Cnc), HIP 44066
        _mk( 8, 43, 17.15,  1, 21, 28,  6.6,  4.66),  # Asellus Borealis (gamma Cnc), HIP 42806
        _mk( 8, 20,  3.86,  1, 27, 13,  3.7,  5.13),  # chi Cnc, HIP 40843
    ], [
        (0, 1), (1, 3), (1, 4), (2, 4), (4, 5),
    ]),
    ('Virgo', [
        _mk(13, 25, 11.58, -1, 11,  9, 40.8,  0.98),  # Spica (alpha Vir), HIP 65474
        _mk(12, 41, 39.64, -1,  1, 26, 57.8,  2.74),  # Porrima (gamma Vir), HIP 61941
        _mk(13,  2, 10.60,  1, 10, 57, 32.9,  2.85),  # Vindemiatrix (epsilon Vir), HIP 63608
        _mk(13, 34, 41.59, -1,  0, 35, 45.0,  3.38),  # Heze (zeta Vir), HIP 66249
        _mk(12, 55, 36.21,  1,  3, 23, 50.9,  3.39),  # Minelauva (delta Vir), HIP 63090
        _mk(14, 46, 14.92,  1,  1, 53, 34.4,  3.73),  # 109 Vir, HIP 72220
        _mk(14, 43,  3.62, -1,  5, 39, 29.5,  3.87),  # mu Vir, HIP 71957
        _mk(12, 19, 54.36, -1,  0, 40,  0.5,  3.89),  # Zaniah (eta Vir), HIP 60129
        _mk(11, 45, 51.56,  1,  6, 31, 45.8,  4.04),  # nu Vir, HIP 57380
        _mk(14, 16,  0.87, -1,  6,  0,  2.0,  4.07),  # Syrma (iota Vir), HIP 69701
        _mk(14, 12, 53.74, -1, 10, 16, 25.3,  4.18),  # Kang (kappa Vir), HIP 69427
        _mk(14,  1, 38.79,  1,  1, 32, 40.3,  4.23),  # tau Vir, HIP 68520
    ], [
        (0, 1), (0, 3), (0, 10), (1, 4), (1, 7), (2, 4), (3, 4), (3, 11),
        (5, 11), (6, 9), (7, 8), (9, 10),
    ]),
    ('Libra', [
        _mk(15, 17,  0.42, -1,  9, 22, 58.5,  2.61),  # Zubeneschamali (beta Lib), HIP 74785
        _mk(14, 50, 52.72, -1, 16,  2, 30.4,  2.75),  # Zubenelgenubi (alpha2 Lib), HIP 72622
        _mk(15,  4,  4.22, -1, 25, 16, 55.1,  3.25),  # Brachium (sigma Lib), HIP 73714
        _mk(15, 35, 31.58, -1, 14, 47, 22.3,  3.91),  # Zubenelhakrabi (gamma Lib), HIP 76333
        _mk(15, 53, 49.53, -1, 16, 43, 45.5,  4.13),  # theta Lib, HIP 77853
    ], [
        (0, 1), (0, 3), (1, 2), (2, 3), (3, 4),
    ]),
    ('Capricornus', [
        _mk(21, 47,  2.44, -1, 16,  7, 38.2,  2.85),  # Deneb Algedi (delta Cap), HIP 107556
        _mk(20, 21,  0.67, -1, 14, 46, 52.9,  3.05),  # Dabih (beta Cap), HIP 100345
        _mk(20, 18,  3.25, -1, 12, 32, 41.5,  3.58),  # Algedi (alpha2 Cap), HIP 100064
        _mk(21, 40,  5.45, -1, 16, 39, 44.3,  3.69),  # Nashira (gamma Cap), HIP 106985
        _mk(21, 26, 40.03, -1, 22, 24, 40.8,  3.77),  # zeta Cap, HIP 105881
        _mk(21,  5, 56.82, -1, 17, 13, 58.3,  4.08),  # theta Cap, HIP 104139
        _mk(20, 51, 49.29, -1, 26, 55,  8.9,  4.12),  # omega Cap, HIP 102978
        _mk(20, 46,  5.74, -1, 25, 16, 15.2,  4.13),  # psi Cap, HIP 102485
        _mk(21, 22, 14.79, -1, 16, 50,  4.4,  4.28),  # iota Cap, HIP 105515
    ], [
        (0, 3), (1, 2), (1, 5), (1, 7), (3, 8), (4, 5), (4, 8), (5, 6),
        (5, 8),
    ]),
    ('Pisces', [
        _mk( 1, 31, 29.01,  1, 15, 20, 45.0,  3.62),  # Alpherg (eta Psc), HIP 7097
        _mk(23, 17,  9.94,  1,  3, 16, 56.2,  3.70),  # gamma Psc, HIP 114971
        _mk( 2,  2,  2.82,  1,  2, 45, 49.5,  3.82),  # Alrescha (alpha Psc), HIP 9487
        _mk(23, 59, 18.69,  1,  6, 51, 48.0,  4.03),  # omega Psc, HIP 118268
        _mk(23, 39, 57.04,  1,  5, 37, 34.7,  4.13),  # iota Psc, HIP 116771
        _mk( 1, 45, 23.63,  1,  9,  9, 27.8,  4.26),  # Torcular (omicron Psc), HIP 8198
        _mk( 1,  2, 56.61,  1,  7, 53, 24.5,  4.27),  # epsilon Psc, HIP 4906
        _mk(23, 27, 58.10,  1,  6, 22, 44.4,  4.27),  # theta Psc, HIP 115830
        _mk( 1, 41, 25.89,  1,  5, 29, 15.4,  4.45),  # nu Psc, HIP 7884
        _mk(23, 42,  2.80,  1,  1, 46, 48.1,  4.49),  # lambda Psc, HIP 116928
        _mk( 1, 53, 33.35,  1,  3, 11, 15.1,  4.61),  # xi Psc, HIP 8833
        _mk( 1, 30, 11.11,  1,  6,  8, 37.8,  4.84),  # mu Psc, HIP 7007
        _mk(23, 26, 55.95,  1,  1, 15, 20.2,  4.95),  # kappa Psc, HIP 115738
        _mk(23, 46, 23.52,  1,  3, 29, 12.5,  4.95),  # 19 Psc, HIP 117245
        _mk( 0, 20, 35.86,  1,  8, 11, 25.0,  5.38),  # 41 Psc, HIP 1645
        _mk( 0, 48, 17.41,  1,  7, 17, 59.7,  5.92),  # 62 Psc, HIP 3760
    ], [
        (0, 5), (1, 12), (2, 5), (2, 10), (3, 4), (3, 14), (4, 7), (4, 13),
        (6, 11), (6, 15), (8, 10), (8, 11), (9, 12), (9, 13), (14, 15),
    ]),
]
