#include "core/NativeSurfaceHost.h"

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
// Scrub infamous Xlib macros so they never collide with C++ identifiers.
#ifdef None
#undef None
#endif
#ifdef Bool
#undef Bool
#endif
#ifdef Status
#undef Status
#endif

#include <cstdint>
#include <cstring>
#include <mutex>

#include "core/Logger.h"
#endif

namespace GlideWrapper {

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
namespace {

std::mutex g_x11ErrorTrapMutex;
bool g_x11ErrorOccurred = false;
int g_x11LastErrorCode = 0;

int HandleTrappedX11Error(Display* /*dpy*/, XErrorEvent* ev) {
  g_x11ErrorOccurred = true;
  g_x11LastErrorCode = ev ? static_cast<int>(ev->error_code) : -1;
  return 0;
}

class ScopedX11ErrorTrap {
 public:
  ScopedX11ErrorTrap() : m_lock(g_x11ErrorTrapMutex) {
    g_x11ErrorOccurred = false;
    g_x11LastErrorCode = 0;
    m_prevHandler = XSetErrorHandler(&HandleTrappedX11Error);
  }

  ~ScopedX11ErrorTrap() { XSetErrorHandler(m_prevHandler); }

  bool ErrorOccurred() const { return g_x11ErrorOccurred; }
  int LastErrorCode() const { return g_x11LastErrorCode; }

 private:
  std::unique_lock<std::mutex> m_lock;
  XErrorHandler m_prevHandler = nullptr;
};

}  // namespace

void NativeSurfaceHost::DetachX11() {
  if (m_x11Display) {
    Display* dpy = static_cast<Display*>(m_x11Display);
    {
      ScopedX11ErrorTrap trap;
      if (m_x11ChildWindow != 0 && !m_x11ParentDestroyed) {
        XDestroyWindow(dpy, static_cast<Window>(m_x11ChildWindow));
      }
      if (m_x11Colormap != 0) {
        XFreeColormap(dpy, static_cast<Colormap>(m_x11Colormap));
      }
      XSync(dpy, False);
    }
    XCloseDisplay(dpy);
  }
}

bool NativeSurfaceHost::SyncBoundsX11(uint32_t& outPixelW,
                                      uint32_t& outPixelH) {
  if (m_mode == Mode::X11Child) {
    if (m_x11ParentDestroyed) {
      outPixelW = 0;
      outPixelH = 0;
      return false;
    }
    if (m_x11Display && m_x11ChildWindow != 0) {
      Display* dpy = static_cast<Display*>(m_x11Display);
      uint32_t targetW = m_pixelWidth;
      uint32_t targetH = m_pixelHeight;
      bool sawConfigure = false;

      while (XEventsQueued(dpy, QueuedAfterReading) > 0) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        if (ev.type == ConfigureNotify &&
            ev.xconfigure.window == static_cast<Window>(m_x11ParentWindow)) {
          if (ev.xconfigure.width > 0 && ev.xconfigure.height > 0) {
            targetW = static_cast<uint32_t>(ev.xconfigure.width);
            targetH = static_cast<uint32_t>(ev.xconfigure.height);
            sawConfigure = true;
          }
        } else if (ev.type == DestroyNotify &&
                   ev.xdestroywindow.window ==
                       static_cast<Window>(m_x11ParentWindow)) {
          m_x11ParentDestroyed = true;
        }
      }

      if (m_x11ParentDestroyed) {
        outPixelW = 0;
        outPixelH = 0;
        return false;
      }

      if (sawConfigure &&
          (targetW != m_pixelWidth || targetH != m_pixelHeight)) {
        {
          ScopedX11ErrorTrap trap;
          XMoveResizeWindow(dpy, static_cast<Window>(m_x11ChildWindow), 0, 0,
                            targetW, targetH);
          XFlush(dpy);
        }
        m_pixelWidth = targetW;
        m_pixelHeight = targetH;
        outPixelW = m_pixelWidth;
        outPixelH = m_pixelHeight;
        return true;
      }
    }
  }
  outPixelW = m_pixelWidth;
  outPixelH = m_pixelHeight;
  return false;
}
#else
void NativeSurfaceHost::DetachX11() {}

bool NativeSurfaceHost::SyncBoundsX11(uint32_t& outPixelW,
                                      uint32_t& outPixelH) {
  outPixelW = m_pixelWidth;
  outPixelH = m_pixelHeight;
  return false;
}
#endif

bool NativeSurfaceHost::AttachX11Child(unsigned long parentWindow) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  if (parentWindow == 0) {
    return false;
  }

  // Open a dedicated private X11 Display connection so we never race with
  // DOSBox's Xlib Display* and never need a late dlopen-time XInitThreads().
  Display* dpy = XOpenDisplay(nullptr);
  if (!dpy) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: XOpenDisplay(nullptr) failed (is DISPLAY "
              "set?).");
    return false;
  }

  Window parent = static_cast<Window>(parentWindow);
  Window root = 0;
  int x = 0;
  int y = 0;
  unsigned int parentW = 0;
  unsigned int parentH = 0;
  unsigned int borderW = 0;
  unsigned int depth = 0;
  Window child = 0;

  {
    ScopedX11ErrorTrap trap;

    // Select StructureNotifyMask on the parent via our private X11 connection
    // BEFORE querying initial geometry so no resize event can be missed.
    // (StructureNotifyMask is non-exclusive and isolated per X11 client.)
    XSelectInput(dpy, parent, StructureNotifyMask);
    int geomOk = XGetGeometry(dpy, parent, &root, &x, &y, &parentW, &parentH,
                              &borderW, &depth);
    XSync(dpy, False);

    if (!geomOk || trap.ErrorOccurred() || parentW == 0 || parentH == 0) {
      GLIDE_LOG(WARN, "WSI",
                "NativeSurfaceHost: XGetGeometry failed for X11 parent 0x"
                    << std::hex << parentWindow << std::dec
                    << " (error_code=" << trap.LastErrorCode() << ").");
      XCloseDisplay(dpy);
      return false;
    }

    XSetWindowAttributes attrs{};
    attrs.background_pixel = BlackPixel(dpy, DefaultScreen(dpy));
    attrs.border_pixel = 0;
    attrs.bit_gravity = NorthWestGravity;
    // Never select ButtonPressMask/KeyPressMask/PointerMotionMask on the child.
    attrs.event_mask = ExposureMask | StructureNotifyMask;

    child = XCreateWindow(
        dpy, parent, 0, 0, parentW, parentH, 0, CopyFromParent, InputOutput,
        CopyFromParent,
        CWBackPixel | CWBorderPixel | CWBitGravity | CWEventMask, &attrs);

    int shapeEventBase = 0;
    int shapeErrorBase = 0;
    if (child != 0 &&
        XShapeQueryExtension(dpy, &shapeEventBase, &shapeErrorBase)) {
      // Empty ShapeInput region -> 100% mouse & keyboard pass-through to host.
      XShapeCombineRectangles(dpy, child, ShapeInput, 0, 0, nullptr, 0,
                              ShapeSet, Unsorted);
    } else if (child != 0) {
      GLIDE_LOG(WARN, "WSI",
                "NativeSurfaceHost: X11 SHAPE extension unavailable; child "
                "window may intercept pointer events.");
    }

    if (child != 0) {
      XMapRaised(dpy, child);
    }
    XSync(dpy, False);

    if (trap.ErrorOccurred() || child == 0) {
      GLIDE_LOG(CRITICAL, "WSI",
                "NativeSurfaceHost: failed to create/map X11 child window "
                "under parent 0x"
                    << std::hex << parentWindow << std::dec
                    << " (error_code=" << trap.LastErrorCode() << ").");
      if (child != 0) {
        XDestroyWindow(dpy, child);
        XSync(dpy, False);
      }
      XCloseDisplay(dpy);
      return false;
    }
  }

  m_x11Display = dpy;
  m_x11ParentWindow = parentWindow;
  m_x11ChildWindow = static_cast<unsigned long>(child);
  m_x11ParentDestroyed = false;
  m_pixelWidth = static_cast<uint32_t>(parentW);
  m_pixelHeight = static_cast<uint32_t>(parentH);
  m_mode = Mode::X11Child;

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost attached in X11Child mode (parent=0x"
                << std::hex << m_x11ParentWindow << ", child=0x"
                << m_x11ChildWindow << std::dec << ", size=" << m_pixelWidth
                << "x" << m_pixelHeight << ", input=click-through).");
  return true;
#else
  (void)parentWindow;
  return false;
#endif
}

bool NativeSurfaceHost::RecreateX11ChildForVisual(unsigned long visualId) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  if (m_mode != Mode::X11Child || !m_x11Display || m_x11ParentWindow == 0 ||
      visualId == 0) {
    return false;
  }

  Display* dpy = static_cast<Display*>(m_x11Display);
  Window parent = static_cast<Window>(m_x11ParentWindow);

  XVisualInfo vtmpl{};
  vtmpl.visualid = static_cast<VisualID>(visualId);
  int numVisuals = 0;
  XVisualInfo* vi = XGetVisualInfo(dpy, VisualIDMask, &vtmpl, &numVisuals);
  if (!vi || numVisuals <= 0) {
    if (vi) XFree(vi);
    GLIDE_LOG(WARN, "WSI",
              "NativeSurfaceHost: XGetVisualInfo found no visual for id 0x"
                  << std::hex << visualId << std::dec << ".");
    return false;
  }

  Window newChild = 0;
  Colormap newCmap = 0;
  const unsigned int w = std::max<uint32_t>(1, m_pixelWidth);
  const unsigned int h = std::max<uint32_t>(1, m_pixelHeight);

  {
    ScopedX11ErrorTrap trap;

    // A dedicated Colormap + explicit CWBorderPixel/CWBackPixel is mandatory
    // in X11 whenever the child's visual or depth differs from its parent
    // (otherwise XCreateWindow fails with BadMatch).
    newCmap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual,
                              AllocNone);
    XSetWindowAttributes attrs{};
    attrs.colormap = newCmap;
    attrs.background_pixel = 0;
    attrs.border_pixel = 0;
    attrs.bit_gravity = NorthWestGravity;
    attrs.event_mask = ExposureMask | StructureNotifyMask;

    newChild = XCreateWindow(
        dpy, parent, 0, 0, w, h, 0, vi->depth, InputOutput, vi->visual,
        CWColormap | CWBackPixel | CWBorderPixel | CWBitGravity | CWEventMask,
        &attrs);

    int shapeEventBase = 0;
    int shapeErrorBase = 0;
    if (newChild != 0 &&
        XShapeQueryExtension(dpy, &shapeEventBase, &shapeErrorBase)) {
      XShapeCombineRectangles(dpy, newChild, ShapeInput, 0, 0, nullptr, 0,
                              ShapeSet, Unsorted);
    }

    if (newChild != 0) {
      XMapRaised(dpy, newChild);
    }
    XSync(dpy, False);

    if (trap.ErrorOccurred() || newChild == 0) {
      GLIDE_LOG(WARN, "WSI",
                "NativeSurfaceHost: failed to recreate X11Child for visual 0x"
                    << std::hex << visualId << std::dec << " (depth="
                    << vi->depth << ", error_code=" << trap.LastErrorCode()
                    << "); keeping existing child.");
      if (newChild != 0) {
        XDestroyWindow(dpy, newChild);
      }
      if (newCmap != 0) {
        XFreeColormap(dpy, newCmap);
      }
      XSync(dpy, False);
      XFree(vi);
      return false;
    }

    // Swap in the new child window and tear down the previous child/colormap.
    if (m_x11ChildWindow != 0 && !m_x11ParentDestroyed) {
      XDestroyWindow(dpy, static_cast<Window>(m_x11ChildWindow));
    }
    if (m_x11Colormap != 0) {
      XFreeColormap(dpy, static_cast<Colormap>(m_x11Colormap));
    }
    XSync(dpy, False);
  }

  const int depth = vi->depth;
  XFree(vi);

  m_x11ChildWindow = static_cast<unsigned long>(newChild);
  m_x11Colormap = static_cast<unsigned long>(newCmap);

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost recreated X11Child for visual 0x"
                << std::hex << visualId << " (child=0x" << m_x11ChildWindow
                << std::dec << ", depth=" << depth << ", size=" << m_pixelWidth
                << "x" << m_pixelHeight << ", input=click-through).");
  return true;
#else
  (void)visualId;
  return false;
#endif
}

bool NativeSurfaceHost::ProbeX11ParentAlive() {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  if (m_mode != Mode::X11Child) {
    return true;
  }
  if (m_x11ParentDestroyed || !m_x11Display || m_x11ParentWindow == 0) {
    return false;
  }
  Display* dpy = static_cast<Display*>(m_x11Display);
  Window root = 0;
  int x = 0;
  int y = 0;
  unsigned int w = 0;
  unsigned int h = 0;
  unsigned int bw = 0;
  unsigned int depth = 0;
  ScopedX11ErrorTrap trap;
  const int ok =
      XGetGeometry(dpy, static_cast<Window>(m_x11ParentWindow), &root, &x, &y,
                   &w, &h, &bw, &depth);
  XSync(dpy, False);
  if (!ok || trap.ErrorOccurred()) {
    m_x11ParentDestroyed = true;
    return false;
  }
  return true;
#else
  return true;
#endif
}

}  // namespace GlideWrapper
