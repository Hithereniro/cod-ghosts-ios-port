// Call of Duty: Ghosts: game-specific host code.
//
// Every address belongs to default.xex 0.0.0.5 (title 415608FC, media 3CC5A411),
// as pinned in disc-manifest.json.

#include "codghosts_pch.h"

#include <algorithm>
#include <cstdint>

// The streamed-texture pool is defragmented on the GPU: sub_82527428 queues the moves and
// sub_82526858(destination, source, size, last) draws each one as a point list whose vertex shader
// reads 64 bytes and memory-exports them to the new address. Most moves slide a texture down by
// 4 KB, so source and destination overlap within one draw. The console's GPU runs the vertices in
// order and reads every source before it is overwritten; Apple GPUs run them in parallel, so parts
// of the source were overwritten first and the texture kept wrong blocks (black rectangles on the
// trees in the opening mission). An overlapping move is therefore drawn in pieces no longer than
// the distance moved, lowest address first. The renderer orders separate memory-export draws that
// touch the same memory, so each piece reads its source before the next one writes over it.
REX_EXTERN(__imp__sub_82526858);
REX_HOOK_RAW(sub_82526858) {
  const uint32_t destination = ctx.r3.u32;
  const uint32_t source = ctx.r4.u32;
  const uint32_t size = ctx.r5.u32;
  const uint32_t last = ctx.r6.u32;
  if (destination >= source || source - destination >= size) {
    __imp__sub_82526858(ctx, base);
    return;
  }
  const uint32_t step = source - destination;
  for (uint32_t offset = 0; offset < size; offset += step) {
    const uint32_t piece = std::min(step, size - offset);
    ctx.r3.u64 = destination + offset;
    ctx.r4.u64 = source + offset;
    ctx.r5.u64 = piece;
    ctx.r6.u64 = offset + piece == size ? last : 0;
    __imp__sub_82526858(ctx, base);
  }
}

// AI state machine: an actor's state (the word at 3904 + 4 * depth, with the depth at +3952)
// selects a 28-byte entry in its type's state table (the type at +3892), and this function jumps
// to the entry's first handler. ReXGlue 0.13.1 took the jump for a switch inside the function,
// read four null targets and compiled it to a trap, so the game died the first time an actor
// entered a new state through it. The replacement runs the same instructions and tail calls the
// handler, as the console does.
REX_HOOK_RAW(sub_822E6128) {
  ctx.r11.u64 = REX_LOAD_U32(ctx.r3.u32 + 3952);
  ctx.r9.u64 = REX_LOAD_U32(ctx.r3.u32 + 3892);
  ctx.r8.u64 = ctx.r11.u64 + 976;
  ctx.r5.u64 = static_cast<uint32_t>(ctx.r9.u32 << 2);
  ctx.r6.u64 = static_cast<uint32_t>(ctx.r8.u32 << 2);
  ctx.r7.s64 = -2106851328 + -23044;  // the state tables, one pointer per type
  ctx.r11.u64 = REX_LOAD_U32(ctx.r6.u32 + ctx.r3.u32);
  ctx.r10.u64 = REX_LOAD_U32(ctx.r5.u32 + ctx.r7.u32);
  ctx.r9.u64 = ctx.r11.u64 * 28;
  ctx.r8.u64 = REX_LOAD_U32(ctx.r9.u32 + ctx.r10.u32);
  ctx.ctr.u64 = ctx.r8.u64;
  REX_MUSTTAIL return rex::ppc::ResolveFunction(ctx.ctr.u32)(ctx, base);
}
