#include "euimage.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *ver = euimg_version();
    assert(ver != NULL && ver[0] != '\0');
    printf("euimg_version: %s\n", ver);

    assert(euimg_last_error() != NULL);
    assert(euimg_last_error()[0] == '\0');

    int max_w = 0;
    int max_h = 0;
    euimg_get_max_dimensions(&max_w, &max_h);
    assert(max_w == EUIMG_DEFAULT_MAX_WIDTH);
    assert(max_h == EUIMG_DEFAULT_MAX_HEIGHT);

    assert(euimg_set_max_dimensions(0, 100) == 0);
    assert(euimg_last_error()[0] != '\0');
    euimg_clear_error();
    assert(euimg_last_error()[0] == '\0');

    assert(euimg_set_max_dimensions(4096, 2048) == 1);
    euimg_get_max_dimensions(&max_w, &max_h);
    assert(max_w == 4096 && max_h == 2048);

    assert(euimg_set_max_dimensions(EUIMG_DEFAULT_MAX_WIDTH, EUIMG_DEFAULT_MAX_HEIGHT) == 1);

    printf("test_euimage (Phase 1 smoke): PASS\n");
    return 0;
}
