#include <stdbool.h>
#include <stdio.h>
#include <string.h>
bool appimage_type2_digest_md5(const char*, char*);
bool appimage_get_elf_section_offset_and_length(const char* path, const char* name, unsigned long* off, unsigned long* len) {
 (void)path;
 if (!strcmp(name, ".digest_md5")) { *off=932096; *len=16; return true; }
 if (!strcmp(name, ".sha256_sig")) { *off=933136; *len=1024; return true; }
 if (!strcmp(name, ".sig_key")) { *off=934160; *len=8192; return true; }
 return false;
}
int main(int argc, char** argv) {
 if(argc!=2) return 2;
 char result[16];
 if(!appimage_type2_digest_md5(argv[1],result)) return 3;
 for(int i=0;i<16;++i) printf("%02x",(unsigned char)result[i]);
 puts("");
 return 0;
}
