/*
 * Optional drop-in main for the key_rgb_beep module.
 *
 * The original User/main.c is intentionally NOT modified.
 * To run this program in Keil:
 *   1. Right-click User/main.c -> Options for File -> uncheck "Include in Target Build".
 *   2. Add this file (main_key_rgb_beep.c) to the USER group.
 *   3. Make sure key_rgb_beep.c is also in the USER group.
 *
 * If you prefer to keep the original main.c in the build, do NOT add this file;
 * instead call KEY_RGB_BEEP_Init() and KEY_RGB_BEEP_Task() from your own main loop.
 */

#include "stm32f10x.h"
#include "key_rgb_beep.h"

/*
 * 【冲突修复】本工程唯一的程序入口在 User/main.c。
 * 原函数名 main() 会与 main.c 的 main() 重复定义，导致链接报错
 * "Symbol main multiply defined"。这里改名为普通函数保留，
 * 不再作为程序入口，文件本身不做删除。
 */
int KEY_RGB_BEEP_MainUnused(void)
{
    KEY_RGB_BEEP_Init();

    for (;;)
    {
        KEY_RGB_BEEP_Task();
    }
}
