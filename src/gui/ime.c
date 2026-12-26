#include <stdio.h>
#include <string.h>

#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/types.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/message_dialog.h>
#include <psp2/ime_dialog.h>
#include <psp2/display.h>
#include <psp2/apputil.h>

#include <vita2d.h>
#include "vita2d_smoothing.h"

#include "guilib.h"
#include "kit.h"
#include "theme.h"
#include "../i18n.h"
#include "../log.h"

#define SCE_IME_DIALOG_MAX_TITLE_LENGTH	(128)
//#define SCE_IME_DIALOG_MAX_TEXT_LENGTH	(512)

#define IME_DIALOG_RESULT_NONE 0
#define IME_DIALOG_RESULT_RUNNING 1
#define IME_DIALOG_RESULT_FINISHED 2
#define IME_DIALOG_RESULT_CANCELED 3


static uint16_t ime_title_utf16[SCE_IME_DIALOG_MAX_TITLE_LENGTH];
static uint16_t ime_initial_text_utf16[SCE_IME_DIALOG_MAX_TEXT_LENGTH];
static uint16_t ime_input_text_utf16[SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1];
static uint8_t ime_input_text_utf8[SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1];

void utf16_to_utf8(uint16_t *src, uint8_t *dst) {
  int i;
  for (i = 0; src[i]; i++) {
    if ((src[i] & 0xFF80) == 0) {
      *(dst++) = src[i] & 0xFF;
    } else if((src[i] & 0xF800) == 0) {
      *(dst++) = ((src[i] >> 6) & 0xFF) | 0xC0;
      *(dst++) = (src[i] & 0x3F) | 0x80;
    } else if((src[i] & 0xFC00) == 0xD800 && (src[i + 1] & 0xFC00) == 0xDC00) {
      *(dst++) = (((src[i] + 64) >> 8) & 0x3) | 0xF0;
      *(dst++) = (((src[i] >> 2) + 16) & 0x3F) | 0x80;
      *(dst++) = ((src[i] >> 4) & 0x30) | 0x80 | ((src[i + 1] << 2) & 0xF);
      *(dst++) = (src[i + 1] & 0x3F) | 0x80;
      i += 1;
    } else {
      *(dst++) = ((src[i] >> 12) & 0xF) | 0xE0;
      *(dst++) = ((src[i] >> 6) & 0x3F) | 0x80;
      *(dst++) = (src[i] & 0x3F) | 0x80;
    }
  }

  *dst = '\0';
}

void utf8_to_utf16(const uint8_t *src, uint16_t *dst) {
  int i;
  for (i = 0; src[i];) {
    if ((src[i] & 0xE0) == 0xE0) {
      *(dst++) = ((src[i] & 0x0F) << 12) | ((src[i + 1] & 0x3F) << 6) | (src[i + 2] & 0x3F);
      i += 3;
    } else if ((src[i] & 0xC0) == 0xC0) {
      *(dst++) = ((src[i] & 0x1F) << 6) | (src[i + 1] & 0x3F);
      i += 2;
    } else {
      *(dst++) = src[i];
      i += 1;
    }
  }

  *dst = '\0';
}

/* False when the Vita refuses the keyboard. */
static bool open_dialog(SceImeType type, const char *title, char *initial_text, int max_text_length) {
  // Convert UTF8 to UTF16
  utf8_to_utf16((const uint8_t *)title, ime_title_utf16);
  utf8_to_utf16((const uint8_t *)initial_text, ime_initial_text_utf16);

  SceImeDialogParam param;
  sceImeDialogParamInit(&param);

  param.sdkVersion = 0x03150021;
  param.supportedLanguages = 0x0001FFFF;
  param.languagesForced = SCE_TRUE;
  param.type = type;
  param.title = ime_title_utf16;
  param.maxTextLength = max_text_length;
  param.initialText = ime_initial_text_utf16;
  param.inputTextBuffer = ime_input_text_utf16;

  int ret = sceImeDialogInit(&param);
  if (ret >= 0)
    return true;
  /* once more with one keyboard only, the least that can be asked for */
  LOGW("menu", "keyboard refused (0x%08X): trying the English one", (unsigned)ret);
  param.supportedLanguages = SCE_IME_LANGUAGE_ENGLISH;
  ret = sceImeDialogInit(&param);
  if (ret < 0)
    LOGE("menu", "the keyboard did not open (0x%08X)", (unsigned)ret);
  return ret >= 0;
}

void oslOskGetText(char *text){
  // Convert UTF16 to UTF8
  utf16_to_utf8(ime_input_text_utf16, ime_input_text_utf8);
  strcpy(text,(char*)ime_input_text_utf8);
}


#define IME_RESULT_SIZE 256   /* smallest buffer handed to the dialog by its callers */
#define ABSENT_FRAMES 180     /* a keyboard not there for 3 s will not come */

int ime_dialog_type(SceImeType type, char *text, const char *title, const char *def) {
  sceCommonDialogSetConfigParam(&(SceCommonDialogConfigParam){});

  char userText[512] = "";
  if (def) {
    snprintf(userText, sizeof(userText), "%s", def);
  }

  int ret = 0;
  // Present the caller's frame: the dialog draws its own frames from here on.
  ui_end();
  if (!open_dialog(type, title, userText, 128)) {
    /* said, and as if the user had closed it: up to 2.0.0-rc.2 VitaMoon waited
     * for ever for a keyboard that was not there */
    kit_error(tr("The keyboard did not open"), "%s", tr("Close VitaMoon, open it again, then try once more."));
    return -1;
  }

  int absent = 0;
  while (1) {
    vita2d_set_smoothing(true);
    vita2d_start_drawing();
    vita2d_clear_screen();
    theme_draw_background();

    SceCommonDialogStatus status = sceImeDialogGetStatus();
    absent = status == IME_DIALOG_RESULT_NONE ? absent + 1 : 0;
    if (absent > ABSENT_FRAMES) {
      LOGW("menu", "no keyboard and no answer from it");
      ret = -1;
      vita2d_end_drawing();
      vita2d_swap_buffers();
      break;
    }
    if (status == IME_DIALOG_RESULT_FINISHED) {
      SceImeDialogResult result;
      memset(&result, 0, sizeof(SceImeDialogResult));
      sceImeDialogGetResult(&result);

      if (result.button == SCE_IME_DIALOG_BUTTON_CLOSE) {
        status = IME_DIALOG_RESULT_CANCELED;
        ret = -1;
      } else {
        oslOskGetText(userText);
        /* Every caller provides at least IME_RESULT_SIZE bytes; 128 characters can
         * take more than that in UTF-8, so cut on a character boundary. */
        size_t len = strlen(userText);
        if (len > IME_RESULT_SIZE - 1) {
          len = IME_RESULT_SIZE - 1;
          while (len > 0 && ((unsigned char)userText[len] & 0xC0) == 0x80)
            len--;
        }
        memcpy(text, userText, len);
        text[len] = '\0';
      }
      // close the frame opened above before leaving
      vita2d_end_drawing();
      vita2d_swap_buffers();
      break;
    }

    vita2d_end_drawing();
    vita2d_common_dialog_update();
    vita2d_swap_buffers();
    sceDisplayWaitVblankStart();
  }

  sceImeDialogTerm();
  return ret;
}

int ime_dialog_string(char *text, const char *title, const char *def) {
  return ime_dialog_type(SCE_IME_TYPE_DEFAULT, text, title, def);
}

int ime_dialog_number(char *text, const char *title, const char *def) {
  return ime_dialog_type(SCE_IME_TYPE_EXTENDED_NUMBER, text, title, def);
}
