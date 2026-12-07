#ifndef DOAXBV_RECOMP_DOA3_SKIN_ADAPTER_H
#define DOAXBV_RECOMP_DOA3_SKIN_ADAPTER_H

#include "d3d_presenter.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Called by the indexed draw seam with a draw it has fully built. True when
   the draw belongs to a girl who wears a DOA3 skin: her own draw is then
   left out, and the first of her draws in a frame put the DOA3 model in
   its place. Off unless RECOMP_DOA3_SKINS is set. docs/doa3-skins.md. */
bool recomp_doa3_skin_draw(const RecompD3dPresenterDrawCommand *draw, uint32_t vertex_data);

#ifdef __cplusplus
}
#endif

#endif
