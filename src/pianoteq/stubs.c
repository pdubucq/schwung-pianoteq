/* Inert stand-ins for libcurl / libfreetype / libfontconfig, which the Move
 * does not ship. Pianoteq links them for its GUI and online features only; a
 * headless host never needs them, so every entry point reports failure.
 * Built three times with -DSTUB_CURL / -DSTUB_FT / -DSTUB_FC. */
#include <stddef.h>
#include <string.h>

#define FAIL_PTR(name) void *name(void) { return NULL; }
#define FAIL_INT(name) int name(void) { return 1; }
#define NOOP(name)     void name(void) { }

#ifdef STUB_CURL
FAIL_PTR(curl_easy_init)
FAIL_PTR(curl_multi_init)
FAIL_PTR(curl_slist_append)
NOOP(curl_easy_cleanup)
NOOP(curl_slist_free_all)
FAIL_INT(curl_easy_getinfo)
FAIL_INT(curl_easy_setopt)
FAIL_INT(curl_multi_add_handle)
FAIL_INT(curl_multi_cleanup)
FAIL_INT(curl_multi_fdset)
FAIL_PTR(curl_multi_info_read)
FAIL_INT(curl_multi_perform)
FAIL_INT(curl_multi_remove_handle)
FAIL_INT(curl_multi_timeout)

static const char *no_protocols[] = { NULL };
static struct {
    int age; const char *version; unsigned version_num; const char *host;
    int features; const char *ssl_version; long ssl_version_num;
    const char *libz_version; const char *const *protocols;
    void *rest[32];
} version_info = { 0, "0.0.0", 0, "aarch64-unknown-linux-gnu", 0, NULL, 0, NULL,
                   no_protocols, { 0 } };
void *curl_version_info(int v) { (void)v; return &version_info; }
#endif

#ifdef STUB_FT
FAIL_INT(FT_Init_FreeType)
FAIL_INT(FT_New_Library)
FAIL_INT(FT_New_Face)
FAIL_INT(FT_New_Memory_Face)
FAIL_INT(FT_Done_Face)
FAIL_INT(FT_Done_FreeType)
FAIL_INT(FT_Done_Library)
FAIL_INT(FT_Done_MM_Var)
FAIL_INT(FT_Face_GetCharVariantIndex)
FAIL_INT(FT_Get_Advance)
FAIL_INT(FT_Get_Char_Index)
FAIL_INT(FT_Get_Glyph_Name)
FAIL_INT(FT_Get_Kerning)
FAIL_INT(FT_Get_MM_Var)
FAIL_INT(FT_Get_Name_Index)
FAIL_INT(FT_Get_Var_Design_Coordinates)
FAIL_INT(FT_Load_Glyph)
FAIL_INT(FT_Load_Sfnt_Table)
FAIL_INT(FT_Outline_Decompose)
FAIL_INT(FT_Reference_Face)
FAIL_INT(FT_Reference_Library)
FAIL_INT(FT_Select_Charmap)
FAIL_INT(FT_Set_Char_Size)
FAIL_INT(FT_Set_Charmap)
FAIL_INT(FT_Set_Named_Instance)
FAIL_INT(FT_Set_Var_Design_Coordinates)
FAIL_INT(FT_Sfnt_Table_Info)
FAIL_INT(FT_Get_Default_Named_Instance)
NOOP(FT_Add_Default_Modules)
NOOP(FT_Set_Default_Properties)
NOOP(FT_Set_Transform)
long FT_MulFix(long a, long b) { return (long)(((long long)a * b + 0x8000) >> 16); }
#endif

#ifdef STUB_FC
FAIL_PTR(FcCharSetCreate)
FAIL_PTR(FcInitLoadConfigAndFonts)
FAIL_PTR(FcLangSetCreate)
FAIL_PTR(FcNameParse)
FAIL_PTR(FcPatternCreate)
FAIL_PTR(FcFontMatch)
NOOP(FcCharSetDestroy)
NOOP(FcConfigDestroy)
NOOP(FcLangSetDestroy)
NOOP(FcPatternDestroy)
NOOP(FcDefaultSubstitute)
int FcCharSetAddChar(void) { return 0; }
int FcConfigSubstitute(void) { return 0; }
int FcLangSetAdd(void) { return 0; }
int FcPatternAdd(void) { return 0; }
int FcPatternAddCharSet(void) { return 0; }
int FcPatternAddLangSet(void) { return 0; }
int FcPatternAddWeak(void) { return 0; }
int FcPatternGetInteger(void) { return 1; }
int FcPatternGetString(void) { return 1; }
#endif
