// Exercise the production hooks against small stand-ins for Nickel's callers.
// This does not load or emulate Nickel, its screen driver, or its touch device.
#define NR_DIR "tmp/nr-test"
#define NR_VERSION_FILE NR_DIR "/version"
#include "../src/nickelrotate.cc"
#include <cassert>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>
#include <QApplication>
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QFontMetrics>
#include <QResizeEvent>
#include <QShowEvent>

extern "C" void nh_log(const char *, ...) {}
extern "C" bool nh_delete_file(const char *) { return true; }
extern "C" bool nh_delete_dir(const char *) { return true; }

// Record restores instead of editing a real PLT. nh_dlhook returns the
// previous target on success, which is non-null for every hook here.
struct Restore { std::string sym; void *target; };
static std::vector<Restore> restores;
static const char *failRestore = nullptr;
extern "C" void *nh_dlhook(void *lib, const char *sym, void *target) {
    assert(lib);
    restores.push_back({sym, target});
    return failRestore && std::strcmp(sym, failRestore) == 0 ? nullptr : target;
}
static void *fakeHookLib(const char *) { static int handle; return &handle; }

class AbstractController {
public:
    virtual ~AbstractController() {}
    virtual int allowed() const { return 15; }
};
class ReadingController : public QObject, public AbstractController {
    Q_OBJECT
public:
    bool audiobook = false;
    int allowed() const override { return audiobook ? 5 : 15; }
};
class N3SettingsReadingController : public QObject, public AbstractController {
    Q_OBJECT
};
class TableOfContentsController : public QObject, public AbstractController {
    Q_OBJECT
};
class UnknownController : public AbstractController {};

static bool stockSensor(const void *) { return false; }
static bool stockForce(void *) { return true; }
static int stockAllowable(const void *, void *controller) {
    auto *value = static_cast<AbstractController *>(controller);
    if (!value) return 1;
    if (nr_force_landscape(nullptr)) return value->allowed() | 10;
    return nr_has_sensor(nullptr) ? value->allowed() : 1;
}
static void stockMenu(void *) {
    assert(nr_has_sensor(nullptr));
    assert(!nr_force_landscape(nullptr));
    // A different thread must not inherit the menu's sensor exception.
    std::thread other([] { assert(!nr_has_sensor(nullptr)); });
    other.join();
}
static void throwingMenu(void *) { throw 42; }
static QTransform stockTransform;
static bool throwMapping = false;
static QPoint stockMap(const QTransform *self, const QPoint &point) { return self->map(point); }
static QPoint stockDeviceMap(const void *, const QPoint &raw) {
    if (throwMapping) throw 42;
    // Firmware uses mirrorXSwapMapper for both spa BW and spa Colour.
    // Preserve that panel mapping before replacing the Qt transform.
    return nr_transform_map(&stockTransform, QPoint(1080 - raw.y(), raw.x()));
}

static QPoint stockNxpDeviceMap(const void *, const QPoint &raw) {
    const QPoint portrait(qBound(0, 1072 - raw.y(), 1071), qBound(0, raw.x(), 1447));
    return nr_transform_map(&stockTransform, portrait);
}

static QObject *stockRotatePopup(QObject *object, QObject *parent) {
    assert(object->parent() == parent);
    auto *popup = static_cast<QWidget *>(object);
    auto *layout = new QVBoxLayout(popup);
    auto *autoRow = new QWidget(popup);
    autoRow->setObjectName("autoRotateContainer");
    layout->addWidget(autoRow);
    auto *first = new QFrame(popup);
    first->setObjectName("dividerLine1");
    first->setFrameShape(QFrame::HLine);
    layout->addWidget(first);
    layout->addWidget(new QWidget(popup));
    auto *second = new QFrame(popup);
    second->setObjectName("dividerLine2");
    second->setFrameShape(QFrame::HLine);
    layout->addWidget(second);
    layout->addWidget(new QWidget(popup));
    autoRow->hide();
    return object;
}

static int selectedItem = -1;
static void stockSelectedItem(QWidget *popup, int selected) {
    selectedItem = selected;
    for (const char *name : {"portraitImage", "landscapeImage"}) {
        auto *icon = popup->findChild<QLabel *>(name);
        const int item = std::strcmp(name, "portraitImage") == 0 ? 1 : 2;
        const bool hit = (selected & 3) == item;
        // A white top-left pixel shows whether the mod turned the icon.
        QImage image(hit ? 70 : 42, 70, QImage::Format_RGB32);
        image.fill(Qt::black);
        image.setPixel(0, 0, qRgb(255, 255, 255));
        icon->setPixmap(QPixmap::fromImage(image));
    }
}

// The firmware uses the hidden Auto label and icon for sizeHint, then applies
// that size again AFTER showing the popup. Record every visible width, not
// only the width after our selection hook returns.
class NativeWidthPopup : public QWidget {
public:
    int savedMask = 5;
    bool fixedIcons = true;
    QString portraitText = "Portrait";
    QString landscapeText = "Landscape";
    QString autoText = "Automatic";
    QList<int> visibleWidths;

    QSize sizeHint() const override {
        auto *label = findChild<QLabel *>("labelAuto");
        auto *icon = findChild<QWidget *>("autoRotateImage");
        return QSize(QFontMetrics(label->font()).horizontalAdvance(label->text()) + 3 * icon->width(),
                     layout()->totalSizeHint().height());
    }
    void setVisible(bool visible) override {
        QWidget::setVisible(visible);
        if (visible) {
            setFixedSize(sizeHint());
            nr_selected_item(this, savedMask);
        }
    }
    void open() {
        // QMenu obtains the native size hint before showing the popup.
        resize(sizeHint());
        show();
        QApplication::processEvents();
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        if (isVisible()) visibleWidths.append(width());
    }
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        visibleWidths.append(width());
    }
};

static QObject *stockWidthPopup(QObject *object, QObject *) {
    auto *popup = static_cast<NativeWidthPopup *>(object);
    auto *layout = new QVBoxLayout(popup);
    layout->setContentsMargins(12, 12, 12, 12);
    auto *container = new QWidget(popup);
    auto *rows = new QVBoxLayout(container);
    rows->setContentsMargins(10, 0, 10, 0);
    layout->addWidget(container);
    auto *autoRow = new QWidget(container);
    autoRow->setObjectName("autoRotateContainer");
    auto *autoLayout = new QHBoxLayout(autoRow);
    auto *autoIcon = new QLabel(autoRow);
    autoIcon->setObjectName("autoRotateImage");
    autoIcon->resize(100, 30);
    autoLayout->addWidget(autoIcon);
    auto *autoLabel = new QLabel(popup->autoText, autoRow);
    autoLabel->setObjectName("labelAuto");
    autoLayout->addWidget(autoLabel);
    rows->addWidget(autoRow);
    autoRow->hide();
    auto *first = new QFrame(container);
    first->setObjectName("dividerLine1");
    first->setFrameShape(QFrame::HLine);
    rows->addWidget(first);
    for (const char *name : {"portraitImage", "landscapeImage"}) {
        auto *row = new QHBoxLayout;
        row->setSpacing(18);
        auto *icon = new QLabel(container);
        icon->setObjectName(name);
        if (popup->fixedIcons) icon->setFixedSize(70, 70);
        row->addWidget(icon);
        const bool portrait = std::strcmp(name, "portraitImage") == 0;
        auto *label = new QLabel(portrait ? popup->portraitText : popup->landscapeText, container);
        label->setObjectName(portrait ? "labelPortrait" : "labelLandscape");
        row->addWidget(label);
        rows->addLayout(row);
    }
    stockSelectedItem(popup, 0);
    return object;
}

// Each label names where its tap goes. The row in use reads
// "<translated label> 180°" with an upside-down icon while it is upright,
// and its plain label while turned; the other row is always plain.
// `labelled` is the row expected to show the turn, or 0 for none.
static void assertTurnedRow(QWidget &popup, int labelled, const QString &portrait = "Portrait",
                            const QString &landscape = "Landscape") {
    const QString suffix = QString::fromUtf8(" 180\u00b0");
    for (int row : {nr::Portrait, nr::Landscape}) {
        const bool turned = labelled == row;
        auto *label = popup.findChild<QLabel *>(row == nr::Portrait ? "labelPortrait" : "labelLandscape");
        const QString base = row == nr::Portrait ? portrait : landscape;
        if (label->text() != (turned ? base + suffix : base))
            fprintf(stderr, "row %d label '%s', expected turn on row %d\n", row, qPrintable(label->text()), labelled);
        assert(label->text() == (turned ? base + suffix : base));
        auto *icon = popup.findChild<QLabel *>(row == nr::Portrait ? "portraitImage" : "landscapeImage");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
        const QImage image = icon->pixmap(Qt::ReturnByValue).toImage();
#else
        const QImage image = icon->pixmap()->toImage();
#endif
        const QPoint marker = turned ? QPoint(image.width() - 1, image.height() - 1) : QPoint(0, 0);
        if (enabled.load()) assert(image.width() == 42); // unselected icon
        assert(image.pixel(marker) == qRgb(255, 255, 255));
    }
}

static void popupSelectionAndWidth() {
    realSelectedItem = stockSelectedItem;
    realRotatePopup = stockWidthPopup;
    enabled.store(true);
    for (bool fixedIcons : {true, false}) {
        for (int translation : {0, 1, 2}) {
            for (int initial : {nr::Portrait, nr::Landscape}) {
                orientation.store(initial);
                NativeWidthPopup popup;
                popup.fixedIcons = fixedIcons;
                if (translation == 1)
                    popup.portraitText = "A longer translated portrait label";
                if (translation == 2)
                    popup.autoText = "A longer translated automatic rotation label";
                assert(nr_rotate_popup(&popup, nullptr) == &popup);
                const int firstHint = popup.sizeHint().width();
                auto *autoIcon = popup.findChild<QWidget *>("autoRotateImage");
                const int other = initial == 1 ? 2 : 1;
                for (int current : {initial, other, initial * 4, other * 4, initial}) {
                    orientation.store(current);
                    const int row = nr::orientationFamily(current);
                    // Device traces contain paired orientation masks, 5 and 10.
                    for (int requested : {row == 1 ? 5 : 10, 0, 3, 15}) {
                        popup.savedMask = requested;
                        popup.visibleWidths.clear();
                        popup.open();
                        assert(!popup.visibleWidths.isEmpty());
                        for (int width : popup.visibleWidths) {
                            if (width != firstHint)
                                fprintf(stderr, "Visible resize: native hint %d, width %d\n", firstHint, width);
                            assert(width == firstHint);
                        }
                        assert(popup.width() == firstHint);
                        assert(popup.width() >= popup.layout()->totalSizeHint().width());
                        // Only the hidden Auto row is selected; no visible row is highlighted.
                        assert(selectedItem == (nr::Portrait | nr::Landscape));
                        assertTurnedRow(popup, current == row ? row : 0, popup.portraitText, popup.landscapeText);
                        popup.hide();
                        // The device's hidden icon goes from 100 to 41 pixels
                        // after layout. The next open must keep the same visible width.
                        autoIcon->resize(41, 30);
                        QApplication::processEvents();
                    }
                }
            }
        }
    }
    enabled.store(false);
    NativeWidthPopup popup;
    nr_rotate_popup(&popup, nullptr);
    auto *autoIcon = popup.findChild<QWidget *>("autoRotateImage");
    assert(autoIcon->minimumWidth() == 0 && autoIcon->maximumWidth() == QWIDGETSIZE_MAX);
    popup.savedMask = 3;
    orientation.store(nr::InvertedPortrait);
    popup.open();
    assert(selectedItem == 3);
    assertTurnedRow(popup, 0);
    assert(!popup.findChild<QFrame *>("dividerLine1")->isHidden());
    popup.hide();
    autoIcon->resize(41, 30);
    assert(autoIcon->width() == 41);
    puts("PASS: native sizing before show, no visible width changes, paired masks, translations and disabled passthrough");
}

static void recordSelectedItem(QWidget *, int selected) { selectedItem = selected; }

// Each label names where its tap goes, so no visible row is highlighted.
// Whatever mask Nickel passes, select the hidden Auto row (Nickel's own 3)
// in every orientation; disabled passes the mask through.
static void allMasksSelectNoVisibleRow() {
    realSelectedItem = recordSelectedItem;
    QWidget popup;
    for (bool active : {true, false}) {
        enabled.store(active);
        for (int current : {nr::Portrait, nr::Landscape, nr::InvertedPortrait, nr::InvertedLandscape}) {
            orientation.store(current);
            for (int mask = 0; mask < 16; ++mask) {
                nr_selected_item(&popup, mask);
                const int expected = active ? nr::Portrait | nr::Landscape : mask;
                if (selectedItem != expected)
                    fprintf(stderr, "mask %d with current %d selected %d, expected %d\n", mask, current, selectedItem, expected);
                assert(selectedItem == expected);
            }
        }
    }
    puts("PASS: no visible row is highlighted for any mask or orientation, with disabled passthrough");
}

static void writeFile(const char *path, const std::string &text) {
    FILE *file = fopen(path, "wb");
    assert(file);
    fputs(text.c_str(), file);
    fclose(file);
}
static std::string versionRecord(const char *id, const char *firmware = "4.46.23836") {
    return std::string("N367-test,4.9.77,") + firmware + ",4.9.77,4.9.77,00000000-0000-0000-0000-000000000" + id;
}
static int runInit(const std::string *record, bool disabled = false) {
    mkdir("tmp", 0755);
    mkdir(NR_DIR, 0755);
    remove(NR_VERSION_FILE);
    remove(NR_DIR "/disabled");
    if (record) writeFile(NR_VERSION_FILE, *record);
    if (disabled) writeFile(NR_DIR "/disabled", "");
    restores.clear();
    enabled.store(false);
    const int result = init();
    remove(NR_VERSION_FILE);
    remove(NR_DIR "/disabled");
    return result;
}
// Every hook NickelHook applied (non-null original) is restored once, in
// table order, with its original target. Unapplied hooks are skipped.
static void assertRestoredApplied() {
    std::size_t next = 0;
    for (nh_hook *hook = hooks; hook->sym; ++hook) {
        if (!*hook->out) continue;
        assert(next < restores.size());
        assert(restores[next].sym == hook->sym && restores[next].target == *hook->out);
        ++next;
    }
    if (next != restores.size())
        fprintf(stderr, "restored %zu hooks, expected %zu\n", restores.size(), next);
    assert(next == restores.size());
}

static void inactiveRestoresHooks() {
    openHookLib = fakeHookLib;
    // Stand-in originals: init only restores them, it never calls them.
    std::vector<void *> originals;
    for (nh_hook *hook = hooks; hook->sym; ++hook) {
        originals.push_back(*hook->out);
        *hook->out = reinterpret_cast<void *>(0x1000 + 0x10 * originals.size());
    }
    const std::string bw = versionRecord("391"), unknown = versionRecord("390");
    // The minimal QPA screen is not 1072x1448, so a supported device stops
    // at the geometry check.
    for (int scenario = 0; scenario < 4; ++scenario) {
        const int result = scenario == 0 ? runInit(nullptr)
                         : scenario == 1 ? runInit(&unknown)
                         : scenario == 2 ? runInit(&bw, true)
                         : runInit(&bw);
        assert(result == 0 && !enabled.load());
        if (restores.empty()) fprintf(stderr, "inactive scenario %d restored no hooks\n", scenario);
        assertRestoredApplied();
    }
    // A hook NickelHook did not apply has no original and must be skipped.
    void *saved = *hooks[2].out;
    *hooks[2].out = nullptr;
    assert(runInit(&unknown) == 0);
    assertRestoredApplied();
    for (const Restore &restore : restores) assert(restore.sym != hooks[2].sym);
    *hooks[2].out = saved;
    // One failed restore must not stop the others.
    failRestore = hooks[0].sym;
    assert(runInit(&unknown) == 0);
    assertRestoredApplied();
    failRestore = nullptr;
    std::size_t index = 0;
    for (nh_hook *hook = hooks; hook->sym; ++hook) *hook->out = originals[index++];
    puts("PASS: inactive init restores every applied hook, skips unapplied ones and survives a failed restore");
}

static void optionalTouchHooks() {
    // Only the touch hooks are optional; init enforces them where needed.
    int count = 0;
    for (nh_hook *hook = hooks; hook->sym; ++hook, ++count)
        assert(hook->optional == (std::strstr(hook->lib, "libkevdevtouch.so") != nullptr));
    assert(count == 13);
    auto savedTransform = realTransformMap;
    auto savedDevice = realMapFromDevice;
    const std::string bw = versionRecord("391"), twoE = versionRecord("386", "4.38.23828");
    // BW needs the touch correction: missing hook means NickelHook rollback.
    realTransformMap = nullptr;
    assert(runInit(&bw) == 1);
    assert(restores.empty());
    // 2E keeps Nickel's own touch transform, so missing touch hooks are fine.
    realMapFromDevice = nullptr;
    assert(runInit(&twoE) == 0);
    assertRestoredApplied();
    realTransformMap = savedTransform;
    realMapFromDevice = savedDevice;
    puts("PASS: touch hooks optional only where Nickel's native transform is kept");
}

// Nickel's OrientationManager::setMask on a Clara without a sensor, as
// disassembled from 4.38.23828 and 4.46.23836. It ignores an unchanged mask.
// Otherwise it emits aboutToUpdate (ReadingView saves markup), keeps the
// current orientation when the mask allows it or picks Portrait or Landscape,
// calls the hooked Qt function, then emits allowedOrientationsUpdated.
static struct { int stored, lock, updates; std::vector<int> changes; } manager;
static void stockOrientationChange(QScreen *screen, Qt::ScreenOrientation o) {
    assert(screen == QGuiApplication::primaryScreen());
    manager.changes.push_back(o);
    orientation.store(o);
}
static void stockSetMask(int mask) {
    if (mask == manager.stored) return;
    manager.stored = mask;
    ++manager.updates;
    const int current = orientation.load();
    const int o = current & mask ? current : mask & nr::Portrait ? nr::Portrait : nr::Landscape;
    nr_orientation_change(QGuiApplication::primaryScreen(), static_cast<Qt::ScreenOrientation>(o));
}
static int stockLockedOrientation(void *) { return manager.lock; }
// RotatePopupController::onPortrait/onLandscape save the paired lock, read
// it back through the PLT and apply it.
static bool lockReadHooked = true;
static void applyLock(int lock) {
    manager.lock = lock;
    stockSetMask(lockReadHooked ? nr_locked_orientation(nullptr) : manager.lock);
}
static void stockPortraitSelected(QObject *) { applyLock(5); }
static void stockLandscapeSelected(QObject *) { applyLock(10); }
static void stockUpdateMask(void *self, void *controller) {
    const int allowable = nr_allowable(self, controller);
    stockSetMask(allowable & nr::Landscape && manager.lock ? manager.lock : allowable);
}
static void expectChanges(std::initializer_list<int> expected) {
    if (manager.changes != std::vector<int>(expected)) {
        fprintf(stderr, "orientation changes:");
        for (int o : manager.changes) fprintf(stderr, " %d", o);
        fprintf(stderr, "; expected");
        for (int o : expected) fprintf(stderr, " %d", o);
        fprintf(stderr, "; orientation %d, lock %d, stored %d\n", orientation.load(), manager.lock, manager.stored);
    }
    assert(manager.changes == std::vector<int>(expected));
    manager.changes.clear();
}
static void tap(int row) {
    if (row == nr::Portrait) nr_portrait_selected(nullptr);
    else nr_landscape_selected(nullptr);
}
// Fresh reader with no saved lock, then taps that reach `target` with the
// lock Nickel would hold there.
static void reach(void *reader, int target) {
    flipped.store(0);
    manager = {};
    orientation.store(nr::Portrait);
    nr_update_mask(nullptr, reader);
    expectChanges({nr::Portrait});
    const int row = nr::orientationFamily(target);
    tap(row == nr::Portrait ? nr::Landscape : nr::Portrait);
    tap(row);
    if (target != row) tap(row);
    assert(orientation.load() == target);
    manager.changes.clear();
}

static void flipsInReader(void *reader, void *home) {
    realOrientationChange = stockOrientationChange;
    realPortraitSelected = stockPortraitSelected;
    realLandscapeSelected = stockLandscapeSelected;
    realUpdateMask = stockUpdateMask;
    realLockedOrientation = stockLockedOrientation;
    enabled.store(true);

    // Every turn between the four orientations takes one tap, one native
    // manager update and one orientation change. The other row is upright.
    const struct { int from, row, to; } turns[] = {
        {nr::Portrait, nr::Portrait, nr::InvertedPortrait},
        {nr::Portrait, nr::Landscape, nr::Landscape},
        {nr::InvertedPortrait, nr::Portrait, nr::Portrait},
        {nr::InvertedPortrait, nr::Landscape, nr::Landscape},
        {nr::Landscape, nr::Landscape, nr::InvertedLandscape},
        {nr::Landscape, nr::Portrait, nr::Portrait},
        {nr::InvertedLandscape, nr::Landscape, nr::Landscape},
        {nr::InvertedLandscape, nr::Portrait, nr::Portrait},
    };
    for (bool hooked : {true, false}) {
        // Without the lock-read hook, same-row taps use the direct fallback.
        lockReadHooked = hooked;
        for (const auto &turn : turns) {
            reach(reader, turn.from);
            const int updates = manager.updates;
            tap(turn.row);
            expectChanges({turn.to});
            const bool fallback = !hooked && nr::orientationFamily(turn.from) == turn.row;
            if (manager.updates != updates + (fallback ? 0 : 1))
                fprintf(stderr, "turn %d -> %d: %d manager updates\n", turn.from, turn.to, manager.updates - updates);
            assert(manager.updates == updates + (fallback ? 0 : 1));
            // The saved preference stays the paired mask.
            assert(manager.lock == (turn.row == nr::Portrait ? 5 : 10));
        }
    }
    lockReadHooked = true;

    // Repeated taps on one row keep alternating, each through the manager.
    reach(reader, nr::Portrait);
    for (int o : {nr::InvertedPortrait, nr::Portrait, nr::InvertedPortrait, nr::Portrait, nr::InvertedPortrait}) {
        const int updates = manager.updates;
        tap(nr::Portrait);
        expectChanges({o});
        assert(manager.updates == updates + 1);
    }
    // The extra bit is only added to the read right after a same-row tap.
    assert(nr_locked_orientation(nullptr) == 5);

    // Home, Library and settings stay upright; the book reopens turned.
    nr_update_mask(nullptr, home);
    expectChanges({nr::Portrait});
    nr_update_mask(nullptr, reader);
    expectChanges({nr::InvertedPortrait});
    // Unscoped calls, such as a reapply after wake, pass through unchanged.
    nr_orientation_change(QGuiApplication::primaryScreen(), Qt::InvertedPortraitOrientation);
    expectChanges({nr::InvertedPortrait});

    // Disabled: every hook passes through and the flip state is left alone.
    enabled.store(false);
    orientation.store(nr::Landscape);
    manager.lock = manager.stored = 10;
    nr_portrait_selected(nullptr);
    expectChanges({nr::Portrait});
    nr_portrait_selected(nullptr);
    expectChanges({});
    assert(nr_locked_orientation(nullptr) == 5);
    nr_update_mask(nullptr, home);
    expectChanges({});
    nr_orientation_change(QGuiApplication::primaryScreen(), Qt::PortraitOrientation);
    expectChanges({nr::Portrait});
    assert(flipped.load() == nr::Portrait);
    flipped.store(0);
    puts("PASS: all eight turns through Nickel's manager or the fallback, reader-only flip and disabled passthrough");
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    abstractType = static_cast<const __cxxabiv1::__class_type_info *>(&typeid(AbstractController));
    realAllowable = stockAllowable;
    realReadingMenu = stockMenu;
    realHasSensor = stockSensor;
    realForceLandscape = stockForce;
    realMapFromDevice = stockDeviceMap;
    realTransformMap = stockMap;
    touchMapping = nr::ReversedLandscapeTouch;
    portraitWidth = 1072;
    portraitHeight = 1448;
    enabled.store(true);

    ReadingController reader;
    N3SettingsReadingController settings;
    TableOfContentsController contents;
    UnknownController unknown;
    auto *controller = static_cast<AbstractController *>(&reader);
    assert(static_cast<void *>(controller) != static_cast<void *>(&reader));
    assert(controllerObject(controller) == static_cast<QObject *>(&reader));
    assert(nr_allowable(nullptr, controller) == 15);
    reader.audiobook = true;
    assert(nr_allowable(nullptr, controller) == 5);
    assert(nr_allowable(nullptr, static_cast<AbstractController *>(&settings)) == 1);
    assert(nr_allowable(nullptr, static_cast<AbstractController *>(&contents)) == 15);
    assert(nr_allowable(nullptr, &unknown) == 1);
    assert(nr_allowable(nullptr, nullptr) == 1);
    assert(!nr_has_sensor(nullptr));  // Auto remains absent outside the scope.
    assert(nr_force_landscape(nullptr)); // The user's config was not changed.
    nr_reading_menu(nullptr);
    assert(!nr_has_sensor(nullptr));
    realReadingMenu = throwingMenu;
    try { nr_reading_menu(nullptr); assert(false); } catch (int) {}
    assert(!permission.inside && !nr_has_sensor(nullptr));

    const QPoint raw(100,200), portrait(880,100);
    // Deliberately wrong cached transform. The correction must replace it.
    stockTransform.translate(400,600);
    orientation.store(nr::Landscape);
    assert(nr_map_from_device(nullptr, raw) == QPoint(1347,880));
    orientation.store(nr::Portrait);
    assert(nr_map_from_device(nullptr, raw) == portrait);
    orientation.store(nr::InvertedLandscape);
    assert(nr_map_from_device(nullptr, raw) == QPoint(100,191));
    orientation.store(nr::Landscape);
    assert(nr_map_from_device(nullptr, QPoint(1222,979)) == QPoint(225,101));
    assert(!mappingTouch);
    assert(nr_transform_map(&stockTransform, portrait) == stockTransform.map(portrait));
    throwMapping = true;
    try { nr_map_from_device(nullptr, raw); assert(false); } catch (int) {}
    assert(!mappingTouch);
    throwMapping = false;
    // Clara 2E must preserve the complete native mapping in every orientation.
    touchMapping = nr::NativeTouch;
    for (int current : {nr::Portrait, nr::Landscape, nr::InvertedLandscape}) {
        orientation.store(current);
        assert(nr_map_from_device(nullptr, raw) == stockTransform.map(portrait));
        assert(!mappingTouch);
    }
    realMapFromDevice = stockNxpDeviceMap;
    stockTransform = QTransform(0, -1, 1, 0, 0, 1072);
    orientation.store(nr::Landscape);
    touchMapping = nr::ReversedLandscapeTouch;
    assert(nr_map_from_device(nullptr, raw) == QPoint(1347,872));
    touchMapping = nr::NativeTouch;
    assert(nr_map_from_device(nullptr, raw) == QPoint(100,200));
    realMapFromDevice = stockDeviceMap;
    touchMapping = nr::ReversedLandscapeTouch;
    enabled.store(false);
    assert(nr_allowable(nullptr, static_cast<AbstractController *>(&settings)) == 15);
    assert(nr_map_from_device(nullptr, raw) == stockTransform.map(portrait));
    realRotatePopup = stockRotatePopup;
    for (bool active : {false, true}) {
        enabled.store(active);
        QWidget parent;
        QWidget popup(&parent);
        assert(nr_rotate_popup(&popup, &parent) == &popup);
        auto *first = popup.findChild<QFrame *>("dividerLine1");
        auto *second = popup.findChild<QFrame *>("dividerLine2");
        assert(first && second && popup.layout()->count() == 5);
        assert(first->isHidden() == active);
        assert(!second->isHidden());
        // Showing the popup must not restore Auto or its separator.
        assert(popup.findChild<QWidget *>("autoRotateContainer")->isHidden());
        parent.show();
        popup.show();
        assert(first->isVisible() == !active && second->isVisible());
    }
    popupSelectionAndWidth();
    allMasksSelectNoVisibleRow();
    reader.audiobook = false;
    flipsInReader(static_cast<AbstractController *>(&reader), static_cast<AbstractController *>(&settings));
    inactiveRestoresHooks();
    optionalTouchHooks();
    puts("PASS: rotation popup hides only the orphan separator, including after show");
    puts("PASS: production hook scopes, controller cross-cast, audiobook mask, touch replacement, disabled passthrough and exception cleanup");
}
#include "hooks_test.moc"
