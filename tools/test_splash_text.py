#!/usr/bin/env python3
"""Test compact six-character settings, legacy defaults and invalid records."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='fx9a-splash-text-') as d:
 p=Path(d)
 (p/'test.c').write_text('''#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "splash_text.h"
int main(void) {
 char decoded[7]; const char alphabet[]=SPLASH_TEXT_ALPHABET;
 const uint16_t legacy[]={0,0xffff,0xa5a5,0x5300,0x5301};
 for(unsigned i=0;i<5;++i) {
  fx9a_splash_text_decode(legacy[i],123456789u,decoded);
  assert(!strcmp(decoded,"4G1ZYS"));
  assert(fx9a_splash_enabled(legacy[i])==(legacy[i]!=0x5300));
 }
 for(unsigned position=0;position<6;++position) {
  for(unsigned character=0;character<37;++character) {
   char text[7]="      ";text[position]=alphabet[character];
   uint32_t code=fx9a_splash_text_encode(text); assert(code<SPLASH_TEXT_LIMIT);
   fx9a_splash_text_decode(SPLASH_TEXT_ON,code,decoded);assert(!strcmp(text,decoded));
   fx9a_splash_text_decode(SPLASH_TEXT_OFF,code,decoded);assert(!strcmp(text,decoded));
  }
 }
 uint32_t random=123;
 for(unsigned i=0;i<10000;++i) {
  random=random*1664525u+1013904223u;
  uint32_t code=random%SPLASH_TEXT_LIMIT;
  fx9a_splash_text_decode(SPLASH_TEXT_ON,code,decoded);
  assert(fx9a_splash_text_encode(decoded)==code);
 }
 fx9a_splash_text_decode(SPLASH_TEXT_ON,0xffffffffu,decoded);assert(!strcmp(decoded,"4G1ZYS"));
 assert(fx9a_splash_text_edit(SPLASH_TEXT_ON,0,0,-1)==36);
 assert(fx9a_splash_text_edit(SPLASH_TEXT_ON,36,0,1)==0);
 assert(fx9a_splash_text_edit(SPLASH_TEXT_ON,36,0,0)==0);
 puts("PASS: compact six-character round trips, legacy fallback, invalid data, editor wrap/space");
}
''')
 subprocess.run([os.environ.get('CC','cc'),'-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'RadioStation/BSP'),str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
