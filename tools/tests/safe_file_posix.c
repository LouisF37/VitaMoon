/* What test_safe_file.c needs of the PC's <sys/stat.h>, whose names clash with
 * those of the Vita's headers. */
#include <sys/stat.h>

int safe_test_mkdir(const char *path) { return mkdir(path, 0777); }

int safe_test_is_folder(const char *path) {
  struct stat st;
  return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

#undef rename   /* vita_rename elsewhere (run.sh) */
int rename(const char *from, const char *to);
int safe_test_rename(const char *from, const char *to) { return rename(from, to); }
