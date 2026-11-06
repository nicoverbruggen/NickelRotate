# Changelog

## v0.2.0

### Added

- Choosing the selected orientation again turns the reader 180 degrees, and choosing it once more turns it back. The other orientation is always shown upright. The turn lasts until reboot, and views outside the reader stay upright. Rotation and touch in all four orientations were confirmed on Clara Colour N367 with firmware 4.46.23852.
- The popup shows where each tap goes: while upright, the option in use shows "180°" after its translated name and an upside-down icon; while turned, it shows the plain name. This has not been tested on a device yet.
- Firmware checks for 4.38.23852 and 4.46.23852, the current releases.

### Changed

- The two touch hooks are optional on Clara 2E, which keeps Nickel's own touch transform. Every other model still rolls back all hooks if either touch hook is missing.

### Fixed

- Hooks left in place while NickelRotate was inactive. On an unsupported model or firmware, with the disable marker, with an unreadable version file or with unexpected screen geometry, NickelRotate now restores every applied hook so Nickel runs unmodified.
- The hidden Auto option being highlighted for orientation masks such as 15. Any mask that allows both portrait and landscape now highlights the current orientation.

## v0.1

### Added

- Manual reader rotation for Clara BW and Clara Colour on firmware 4.45 and newer within 4.x.
- Experimental support for Clara HD and Clara 2E on firmware 4.38.23684 and newer within 4.x. These models have not been tested on hardware.
- Support for the Clara BW P365 revision, also untested on hardware.
- A disable marker and NickelHook uninstall and startup recovery support.
- NickelBench annotations and build checks, GitHub check and release workflows, and contribution documentation.

### Fixed

- Misaligned landscape touch coordinates on Clara BW and Clara Colour.
- The extra separator above Portrait when Auto rotation is hidden.
- The initial Portrait selection and popup width for selected icons and translated labels, with 12 pixels of extra padding after each label.
- Popup width changing on open or after switching orientation. The constructor now stabilizes the hidden geometry used by Nickel's native width calculation.
