/*
 * The installed package's other face: a program outside the source tree that
 * takes the SDL backend through find_package alone. It names no target, no
 * include directory and no FetchContent of its own, so the two dependencies the
 * backend's interface carries have to arrive as package files that the prefix it
 * was pointed at really installed.
 *
 * Running it is the half a headless machine can still check: the platform is
 * asked for its dummy video driver, so a window that exists nowhere is opened,
 * measured and destroyed through the same hooks a page is drawn through. The
 * numbers the backend reports are compared with the numbers the header it was
 * compiled against states, which is what catches a package that installed one
 * revision's archive beside another's headers.
 */
#include <stdio.h>

#include "cf/backend.h"

int main(void) {
    const cf_backend backend = cf_backend_sdl(
        &(cf_sdl_config){.title = "installed consumer", .width = 320u, .height = 200u});

    if (backend.abi_version != CF_BACKEND_ABI_VERSION) {
        printf("the library answers ABI %u, the header says %u\n", backend.abi_version,
               (unsigned)CF_BACKEND_ABI_VERSION);
        return 1;
    }

    /* The size is the other half of the same agreement: slots are appended, so a
     * struct that came from another revision of this header is a different size. */
    if (backend.size != sizeof(cf_backend)) {
        printf("the library was built against a %u-byte contract, this unit sees %u\n",
               backend.size, (unsigned)sizeof(cf_backend));
        return 1;
    }

    if (backend.present == NULL || backend.surface == NULL || backend.destroy == NULL) {
        puts("the backend came with holes in it");
        return 1;
    }

    /* An output has an extent before anything is drawn on it, and a shell is
     * allowed to present a frame that submitted nothing. */
    backend.present(backend.user_data);

    const cf_size surface = backend.surface(backend.user_data);

    if (surface.width <= 0.0f || surface.height <= 0.0f) {
        printf("the output measures %g x %g\n", (double)surface.width, (double)surface.height);
        backend.destroy(backend.user_data);
        return 1;
    }

    backend.destroy(backend.user_data);

    printf("installed sdl backend: abi %u, surface %gx%g\n", backend.abi_version,
           (double)surface.width, (double)surface.height);

    return 0;
}
