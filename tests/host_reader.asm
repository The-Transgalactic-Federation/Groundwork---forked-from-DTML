; This Source Code Form is subject to the terms of the Mozilla Public
; License, v. 2.0. If a copy of the MPL was not distributed with this
; file, You can obtain one at https://mozilla.org/MPL/2.0/.

; Made-up file readers for host.exe (tests\integration.py), one for each form the loader accepts: the first bytes it
; expects, in the code. Nothing calls them; the test writes their addresses into the list. The second form stands twice,
; as in a game that has its reader twice.
PUBLIC g_reader, g_reader_a, g_reader_b
.code
ALIGN 16
g_reader LABEL BYTE
    db 041h, 057h, 041h, 056h, 041h, 055h, 041h, 054h, 055h, 057h, 056h, 053h, 048h, 081h, 0ech, 028h
    db 004h, 000h, 000h, 048h, 08dh, 0bch, 024h, 080h, 000h, 000h, 000h, 049h, 089h, 0cch, 048h, 08dh
    db 074h, 024h, 070h, 048h, 089h, 0d3h, 048h, 089h, 07ch, 024h, 070h, 0c6h, 084h, 024h, 080h, 000h
    db 0c3h
ALIGN 16
g_reader_a LABEL BYTE
    db 041h, 056h, 055h, 057h, 056h, 053h, 048h, 083h, 0c4h, 080h, 048h, 08dh, 07ch, 024h, 070h, 0c6h
    db 044h, 024h, 070h, 000h, 048h, 089h, 0ceh, 048h, 089h, 0d3h, 048h, 089h, 07ch, 024h, 060h, 048h
    db 0c7h, 044h, 024h, 068h, 000h, 000h, 000h, 000h, 0e8h, 011h, 011h, 011h, 011h, 048h, 085h, 0c0h
    db 074h, 056h, 048h, 08bh, 056h, 008h, 048h, 08bh, 00eh, 04ch, 08dh, 044h, 024h, 060h, 0c3h
ALIGN 16
g_reader_b LABEL BYTE
    db 041h, 056h, 055h, 057h, 056h, 053h, 048h, 083h, 0c4h, 080h, 048h, 08dh, 07ch, 024h, 070h, 0c6h
    db 044h, 024h, 070h, 000h, 048h, 089h, 0ceh, 048h, 089h, 0d3h, 048h, 089h, 07ch, 024h, 060h, 048h
    db 0c7h, 044h, 024h, 068h, 000h, 000h, 000h, 000h, 0e8h, 011h, 011h, 011h, 011h, 048h, 085h, 0c0h
    db 074h, 056h, 048h, 08bh, 056h, 008h, 048h, 08bh, 00eh, 04ch, 08dh, 044h, 024h, 060h, 0c3h
END
