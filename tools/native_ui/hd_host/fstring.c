#include <furi.h>
#undef furi_string_alloc_set
#undef furi_string_set
#undef furi_string_cat
struct FuriString { char* p; };
FuriString* furi_string_alloc(void){ FuriString* s=malloc(sizeof *s); s->p=strdup(""); return s; }
FuriString* furi_string_alloc_set_str(const char* o){ FuriString* s=malloc(sizeof *s); s->p=strdup(o); return s; }
FuriString* furi_string_alloc_set(const FuriString* o){ return furi_string_alloc_set_str(o->p); }
FuriString* furi_string_alloc_printf(const char* fmt, ...){ char b[1024]; va_list a; va_start(a,fmt); vsnprintf(b,sizeof b,fmt,a); va_end(a); return furi_string_alloc_set_str(b); }
void furi_string_free(FuriString* s){ free(s->p); free(s); }
void furi_string_set_str(FuriString* s, const char* o){ char* n=strdup(o); free(s->p); s->p=n; }
void furi_string_set(FuriString* s, const FuriString* o){ furi_string_set_str(s,o->p); }
void furi_string_set_strn(FuriString* s, const char* o, size_t n){ char* x=strndup(o,n); free(s->p); s->p=x; }
const char* furi_string_get_cstr(const FuriString* s){ return s->p; }
size_t furi_string_size(const FuriString* s){ return strlen(s->p); }
char furi_string_get_char(const FuriString* s, size_t i){ return s->p[i]; }
void furi_string_left(FuriString* s, size_t n){ if(n<strlen(s->p)) s->p[n]=0; }
void furi_string_right(FuriString* s, size_t n){ size_t l=strlen(s->p); if(n>=l){s->p[0]=0;return;} memmove(s->p,s->p+n,l-n+1); }
void furi_string_cat_str(FuriString* s, const char* o){ size_t a=strlen(s->p),b=strlen(o); s->p=realloc(s->p,a+b+1); memcpy(s->p+a,o,b+1); }
void furi_string_cat(FuriString* s, const FuriString* o){ furi_string_cat_str(s,o->p); }
