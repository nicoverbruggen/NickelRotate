#ifndef NICKELROTATE_POLICY_H
#define NICKELROTATE_POLICY_H

#include <string>

namespace nr {

enum Orientation { Portrait = 1, Landscape = 2, InvertedPortrait = 4, InvertedLandscape = 8 };
struct Point { int x; int y; };

enum TouchMapping { UnsupportedDevice, NativeTouch, ReversedLandscapeTouch };
TouchMapping touchMappingForVersionRecord(const std::string &record);
bool supportedVersionRecord(const std::string &record);
bool readingController(const char *name);
bool validOrientation(int orientation);
Point rotatePoint(Point point, int orientation, int portraitWidth, int portraitHeight);
// Portrait or Landscape for an orientation and its 180-degree turn, else 0.
int orientationFamily(int orientation);
// The orientation to show: in the reader, each family in `flipped` turns
// 180 degrees; elsewhere both stay upright. Other values pass through.
int applyFlip(int orientation, int flipped, bool reader);

// Used only while calling Nickel's permission or reading-menu functions.
// Nesting must restore the previous policy, including when a call throws.
struct Permission {
    bool inside;
    bool landscape;
};
class PermissionScope {
public:
    PermissionScope(Permission &state, bool landscape) : state_(state), saved_(state) {
        state_ = {true, landscape};
    }
    ~PermissionScope() { state_ = saved_; }
    PermissionScope(const PermissionScope &) = delete;
    PermissionScope &operator=(const PermissionScope &) = delete;
private:
    Permission &state_;
    Permission saved_;
};

}
#endif
