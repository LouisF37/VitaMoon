#ifndef SAFE_FILE_H
#define SAFE_FILE_H

/* Files that must not be lost: the settings, the PCs, the sessions, the
 * favourites... Writing over a file empties it first, so an app closed at that
 * moment left nothing (up to 2.0.0-rc.2). The new content is written next to
 * the file, as <name>.new, and takes its place once it is whole. */

#include <stdbool.h>
#include <stdio.h>

/* Opens what will replace the file; NULL when it cannot be written. */
FILE *safe_file_write(const char *path);

/* Closes it and puts it in the place of the file. ok: false when something went
 * wrong while writing. False when the file could not be replaced: it is then as
 * it was. */
bool safe_file_done(FILE *f, const char *path, bool ok);

/* Opens the file to read it as text; NULL when there is none. */
FILE *safe_file_read(const char *path);

/* An app closed between the two steps of safe_file_done() left the new content
 * without its place: it takes it. safe_file_read() does it; for what reads the
 * file by its name. */
void safe_file_recover(const char *path);

#endif // SAFE_FILE_H
