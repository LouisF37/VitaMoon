
/* The room every caller gives to what is typed: a smaller one was written past
 * its end by a long text (up to 2.0.0-rc.4, a bitrate of more than 63 digits). */
#define IME_TEXT_SIZE 256

int ime_dialog_string(char *text, const char *title, const char *def);
int ime_dialog_number(char *text, const char *title, const char *def);
