CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -g
SANITIZERS ?= -fsanitize=address,undefined

.PHONY: test integration clean

test: test_rsp test_target test_session
	./test_rsp
	./test_target
	./test_session

test_rsp: test_rsp.c ../../os/various/gdbserver/gdb_rsp.c ../../os/various/gdbserver/gdb_rsp.h
	$(CC) $(CFLAGS) $(SANITIZERS) -I../../os/various/gdbserver test_rsp.c ../../os/various/gdbserver/gdb_rsp.c -o $@

test_target: test_target.c ../../os/various/gdbserver/gdb_target.c ../../os/various/gdbserver/gdb_target.h ../../os/various/gdbserver/gdb_arm.c ../../os/various/gdbserver/gdb_arm.h
	$(CC) $(CFLAGS) $(SANITIZERS) -I../../os/various/gdbserver test_target.c ../../os/various/gdbserver/gdb_target.c ../../os/various/gdbserver/gdb_arm.c -o $@

integration: test_gdb_peer
	./test_gdb_peer

test_session: test_session.c ../../os/various/gdbserver/gdb_rsp.c ../../os/various/gdbserver/gdb_target.c ../../os/various/gdbserver/gdb_session.c ../../os/various/gdbserver/gdb_rsp.h ../../os/various/gdbserver/gdb_target.h ../../os/various/gdbserver/gdb_session.h
	$(CC) $(CFLAGS) $(SANITIZERS) -I../../os/various/gdbserver $(filter %.c,$^) -o $@

test_gdb_peer: test_gdb_peer.c ../../os/various/gdbserver/gdb_rsp.c ../../os/various/gdbserver/gdb_target.c ../../os/various/gdbserver/gdb_session.c ../../os/various/gdbserver/gdb_arm.c ../../os/various/gdbserver/gdb_rsp.h ../../os/various/gdbserver/gdb_target.h ../../os/various/gdbserver/gdb_session.h ../../os/various/gdbserver/gdb_arm.h
	$(CC) $(CFLAGS) $(SANITIZERS) -I../../os/various/gdbserver $(filter %.c,$^) -o $@

clean:
	rm -f test_rsp test_target test_session test_gdb_peer
