/*
 * gtetrinet-ng — crash handling. A crash prints what it can to stderr and exits with
 * 128+signal. Release builds with Warpzone also leave a crash note that the next start sends
 * to Warpzone's feedback API.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GTN_FAULT_H
#define GTN_FAULT_H

void gtn_fault_install(void);
/* A real fault that is not a crash: logged with a FAULT: prefix, its name reported to Warpzone. */
void gtn_fault(const char *what, const char *detail);
/* Tests only: crash the way a real fault would (exits 77 under ASan, which has no handler). */
void gtn_fault_test_crash(void);

#endif
