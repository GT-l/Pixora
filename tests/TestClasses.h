#pragma once

#include <QObject>

// 所有业务类位于 pixora 命名空间；测试代码统一引入以简化书写。
#include "PixoraTypes.h"
using namespace pixora;

class TestDatabase : public QObject { Q_OBJECT private slots: void initTestCase(); void schema(); void photoCrud(); void reviewSession(); void cleanupTestCase(); };
class TestReviewEngine : public QObject { Q_OBJECT private slots: void initTestCase(); void keepAndReject(); void noPhysicalDelete(); void canReverseState(); void removeProgress(); void wrapAtEnd(); void sessionPersist(); void cleanupTestCase(); };
class TestFileSystem : public QObject { Q_OBJECT private slots: void supportedFormats(); void fileIdentityStable(); void scanFolder(); void copyAndConflict(); void trashKeepsOriginal(); void cleanupTestCase(); };
class TestImageCache : public QObject { Q_OBJECT private slots: void initTestCase(); void decodePng(); void memoryCache(); void diskCache(); void cleanupTestCase(); };
class TestPhotoManager : public QObject { Q_OBJECT private slots: void initTestCase(); void ratingPersist(); void colorPersist(); void combinedFilter(); void selection(); void cleanupTestCase(); };
class TestOrganizer : public QObject { Q_OBJECT private slots: void initTestCase(); void previewCounts(); void copyByRating(); void conflictRename(); void noSilentOverwrite(); void cleanupTestCase(); };
class TestUpdateChecker : public QObject { Q_OBJECT private slots: void versionCompare(); };
