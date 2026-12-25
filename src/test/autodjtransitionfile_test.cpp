#include "library/autodj/autodjtransitionfile.h"

#include <gtest/gtest.h>

using namespace mixxx::autodjtransitionfile;

namespace {

const TrackLocation kTrack1 = {QStringLiteral("/music"), QStringLiteral("a/\u00f8 \"1\".mp3")};
const TrackLocation kTrack2 = {QString(), QStringLiteral("/other/2.mp3")};

} // namespace

TEST(AutoDJTransitionFileTest, WriteAndRead) {
    const QList<Transition> transitions = {
            Transition{kTrack1, kTrack2, {100.0 / 3.0, 60, 0}},
            Transition{kTrack2, kTrack1, {0.1, 1000.123456789, 1e-7}}};
    EXPECT_EQ(transitions, fromJson(toJson(transitions)));
    EXPECT_EQ(QList<Transition>(), fromJson(toJson({})));
}

TEST(AutoDJTransitionFileTest, RejectDamagedFile) {
    const QByteArray json = toJson({Transition{kTrack1, kTrack2, {40, 60, 0}}});
    ASSERT_TRUE(fromJson(json));

    EXPECT_FALSE(fromJson(QByteArray()));
    EXPECT_FALSE(fromJson("[]"));
    EXPECT_FALSE(fromJson("{\"transitions\": []}"));
    EXPECT_FALSE(fromJson(json.left(json.size() / 2)));
    // A missing value, one of another type, and a newer format.
    EXPECT_FALSE(fromJson(QByteArray(json).replace("\"startSecond\"", "\"start\"")));
    EXPECT_FALSE(fromJson(QByteArray(json).replace("\"/music\"", "1")));
    EXPECT_FALSE(fromJson(QByteArray(json).replace("\"fadeEndSecond\": 60",
            "\"fadeEndSecond\": \"60\"")));
    EXPECT_FALSE(fromJson(QByteArray(json).replace("Version\": 1", "Version\": 2")));
}
