/* Placed in the Public Domain. */

/* The shell for the user's own commands: ProxyCommand, sftp's ! and others. */

#include "includes.h"

#include <sys/types.h>
#include <sys/wait.h>

#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "log.h"
#include "misc.h"

/* https://uapi-group.org/specifications/specs/elf_dlopen_metadata/ */
#define SHELL_SONAME	"libglibc-shell.so.1"
#define SHELL_NOTE \
	"[{\"feature\":\"shell\"," \
	"\"description\":\"Run commands for who has no $SHELL\"," \
	"\"priority\":\"recommended\",\"soname\":[\"" SHELL_SONAME "\"]}]"
static const struct {
	u_int32_t namesz, descsz, type;
	char vendor[4];
	char json[sizeof(SHELL_NOTE)];
} shell_note __attribute__((used, aligned(4), section(".note.dlopen"))) = {
	4, sizeof(SHELL_NOTE), 0x407c0c0a, "FDO", SHELL_NOTE
};

/*
 * For a child process: becomes $SHELL, which runs cmd, or which asks for
 * commands if cmd is NULL.  Without $SHELL it is the system's, run by
 * system(), whose library is opened for that alone.  Returns only if there
 * is no shell, and has said so.
 */
void
exec_shell(const char *cmd)
{
	__typeof__(system) *dl_system;
	char *shell;
	void *lib;
	int status;

	if ((shell = getenv("SHELL")) != NULL && *shell != '\0') {
		if (cmd != NULL)
			execl(shell, shell, "-c", cmd, (char *)NULL);
		else
			execl(shell, shell, (char *)NULL);
		error("Couldn't execute \"%s\": %s", shell, strerror(errno));
		return;
	}
	if ((lib = dlopen(SHELL_SONAME, RTLD_NOW)) == NULL ||
	    (*(void **)&dl_system = dlsym(lib, "system")) == NULL) {
		error("$SHELL is not set, and there is no other shell: %s",
		    dlerror());
		return;
	}
	if ((status = dl_system(cmd != NULL ? cmd : "exec sh")) == -1) {
		error("Couldn't execute a shell: %s", strerror(errno));
		return;
	}
	if (WIFSIGNALED(status)) {
		ssh_signal(WTERMSIG(status), SIG_DFL);
		kill(getpid(), WTERMSIG(status));
	}
	_exit(WEXITSTATUS(status));
}
