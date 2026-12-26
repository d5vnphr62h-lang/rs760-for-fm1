#include <assert.h>
#include <string.h>
#include "../firmware/fm1/s760_format.h"

int main(void)
{
    char line[48];
    char small[5];
    char empty[1];

    assert(s760_format(line, sizeof line, "PART %02u / CH %02u", 3u, 16u) == 16);
    assert(strcmp(line, "PART 03 / CH 16") == 0);

    s760_format(line, sizeof line, "LEV %03u  PAN %+03d", 100u, -7);
    assert(strcmp(line, "LEV 100  PAN -07") == 0);

    s760_format(line, sizeof line, "OUT %c   OCT %+d", 'B', -2);
    assert(strcmp(line, "OUT B   OCT -2") == 0);

    s760_format(line, sizeof line, "RX CH%02u NOTE%03u", 16u, 127u);
    assert(strcmp(line, "RX CH16 NOTE127") == 0);

    s760_format(line, sizeof line, "TVF %03u RES %03u", 5u, 42u);
    assert(strcmp(line, "TVF 005 RES 042") == 0);

    s760_format(line, sizeof line, "%% %u %d", 4u, -12);
    assert(strcmp(line, "% 4 -12") == 0);

    assert(s760_format(small, sizeof small, "abcdef") == 6);
    assert(strcmp(small, "abcd") == 0);

    assert(s760_format(empty, sizeof empty, "x") == 1);
    assert(empty[0] == '\0');
    return 0;
}
