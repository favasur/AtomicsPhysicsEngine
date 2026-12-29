// macOS window bridge: a CAMetalLayer-backed subview over the SDL OpenGL menu view.
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <map>

@interface AtomLayerView : NSView
@end

@implementation AtomLayerView
- (BOOL)wantsUpdateLayer { return YES; }
- (void)updateLayer {
  CAMetalLayer* layer = (CAMetalLayer*)[self layer];
  if (!layer) return;
  // Match the non-HighDPI SDL window coordinates used by the menu and input.
  layer.frame = self.bounds;
  layer.contentsScale = 1.0;
  layer.drawableSize = CGSizeMake(self.bounds.size.width, self.bounds.size.height);
}
- (void)setFrameSize:(NSSize)newSize {
  [super setFrameSize:newSize];
  [self updateLayer];
}
@end

namespace {
// Raw pointers into objects that the view hierarchy keeps alive.
std::map<void*, void*> views;
std::map<void*, void*> layers;
}  // namespace

extern "C" void* atomicsMetalViewForWindow(SDL_Window* window) {
  if (!window) return nullptr;
  SDL_SysWMinfo info;
  SDL_VERSION(&info.version);
  if (!SDL_GetWindowWMInfo(window, &info) || !info.info.cocoa.window) return nullptr;
  NSWindow* win = info.info.cocoa.window;
  const void* key = (__bridge const void*)win;
  auto it = layers.find((void*)key);
  if (it != layers.end()) return it->second;
  NSView* content = [win contentView];
  if (!content) return nullptr;
  AtomLayerView* view = [[AtomLayerView alloc] initWithFrame:[content bounds]];
  [view setWantsLayer:YES];
  CAMetalLayer* layer = [CAMetalLayer layer];
  layer.opaque = YES;
  [view setLayer:layer];
  [view setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
  [view setHidden:YES];
  [content addSubview:view positioned:NSWindowAbove relativeTo:nil];
  [view updateLayer];
  views[(void*)key] = (__bridge void*)view;
  layers[(void*)key] = (__bridge void*)layer;
  return layers[(void*)key];
}

extern "C" void atomicsMetalViewShow(void* layer, bool show) {
  if (!layer) return;
  for (auto& kv : layers)
    if (kv.second == layer) {
      NSView* view = (__bridge NSView*)views[kv.first];
      if (!view) return;
      if (show) {
        [view setHidden:NO];
        [view updateLayer];
      } else {
        [view setHidden:YES];
      }
      return;
    }
}
