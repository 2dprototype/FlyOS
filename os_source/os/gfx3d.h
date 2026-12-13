#pragma once
#include "gfx.h"
#define SCR_W 240
#define SCR_H 180
struct Surface { int w,h; u32* px; };
// FlyGL: a small immediate-mode 3D API (16.16 fixed point, z-buffer, lighting, textures)
#define FX(v) ((i32)((v)*65536))
namespace fgl {
enum Prim { TRIANGLES, QUADS };
enum Mode { FLAT, SMOOTH, TEXTURED, WIREFRAME };
bool init(); void shutdown();
void clearDepth(); void background(u32 top,u32 bottom); u32* pixels();
void loadIdentity(); void pushMatrix(); void popMatrix();
void translate(i32 x,i32 y,i32 z); void scale(i32 s);
void rotateX(int a); void rotateY(int a); void rotateZ(int a);
void shadeMode(Mode); void color(int r,int g,int b); void bindTexture(const Surface*);
void cullFace(bool);
void begin(Prim); void normal(i32 x,i32 y,i32 z); void texCoord(int u,int v); void vertex(i32 x,i32 y,i32 z); void end();
u32 triangles();   // triangles rasterised since last clearDepth()
}
