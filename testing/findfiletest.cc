// *** REPRO BRANCH: this branch intentionally REMOVES the findFile() guard so
// *** the Windows CI run goes RED and proves the bug reported in the PR #1178
// *** review thread is real. Do not merge this branch. The test itself is the
// *** same as on cpprestsdk-is-dead-windows-path-test, where the guard is in
// *** place and these tests pass.
//
// Tests for the web server's static-file path guard (PR #1178 review thread).
//
// The review asked whether the rewritten web server can be tricked into serving
// files outside the theme/data folders on Windows, e.g. "D:/secret.txt" or
// "X:perf-secret.txt" when X: is a subst'ed drive or a mapped network drive.
//
// The request handler extracts the file name with fs::path(path).filename() and
// passes it to findFile(). findFile() used to reject only empty and absolute
// (is_absolute()) names. On Windows that is not enough: "X:file" has a
// root-name ("X:") but no root-directory, so is_absolute() is false, yet
// operator/= replaces a theme path on another drive with it and the OS resolves
// it against that drive's current folder, leaking files from another drive.
// findFile() now also rejects root-names (drives/UNC) and ".." traversal.
//
// The drive-letter and backslash cases below are Windows-specific: on POSIX a
// name like "X:file" is just an ordinary relative path with no leak potential,
// so those assertions only run on Windows. The portable cases (UNC "//", "..",
// empty, plain relative names) run everywhere.

#include "common.hh"

#include "game/fs.hh"

#include <stdexcept>
#include <string>

namespace {
	struct UnitTest_FindFilePaths: public testing::Test {};

	/// The name must be rejected by findFile()'s guard (it throws std::logic_error)
	/// before any theme-path lookup happens.
	void expectRejected(std::string const& name) {
		EXPECT_THROW(findFile(name), std::logic_error) << "findFile() accepted a path-like file name: " << name;
	}

	/// The name must pass findFile()'s guard. Without a loaded config schema,
	/// getThemePaths() throws std::logic_error ("missing from config schema") and
	/// an empty theme tree makes findFile() throw std::runtime_error ("cannot find
	/// file"); both are fine and prove the guard let the name through. What must
	/// not happen is the guard's own rejection, whose message starts with
	/// "findFile expects".
	void expectPassesGuard(std::string const& name) {
		try {
			findFile(name);
		}
		catch (std::logic_error const& e) {
			std::string const message = e.what();
			if (message.rfind("findFile expects", 0) == 0)
				ADD_FAILURE() << "findFile() guard rejected a plain relative name: " << name << " (" << message << ")";
			// Any other logic_error (e.g. the config schema not being loaded in the
			// test environment) means the guard passed the name through.
		}
		catch (std::exception const&) {
			// std::runtime_error ("cannot find file") is expected without a real
			// theme tree; the guard let the name through, which is what we test.
		}
	}
}

TEST_F(UnitTest_FindFilePaths, windowsDriveColonSlashIsRejected) {
#ifdef _WIN32
	// "D:/secret.txt": absolute on Windows (root-directory), rejected by is_absolute().
	expectRejected("D:/secret.txt");
	expectRejected("D:\\secret.txt");
#endif
}

TEST_F(UnitTest_FindFilePaths, windowsDriveColonNoSlashIsRejected) {
#ifdef _WIN32
	// "X:file" is NOT absolute on Windows (no root-directory), so is_absolute()
	// alone does not catch it. This is the spelling the PR review flagged as the
	// likely leak: it resolves against the current directory of drive X:. The
	// root-name guard must reject it.
	expectRejected("X:perf-secret.txt");
	expectRejected("X:secret.txt");
	expectRejected("D:no-such-file.txt");
#endif
}

TEST_F(UnitTest_FindFilePaths, uncPathsAreRejected) {
	// UNC paths have a root-name ("//server") and are rejected. "//" is a
	// root-name on POSIX too, so this runs everywhere.
	expectRejected("//server/share/file.txt");
#ifdef _WIN32
	expectRejected("\\\\server\\share\\file.txt");
#endif
}

TEST_F(UnitTest_FindFilePaths, dotDotTraversalIsRejected) {
	// Parent-directory traversal must not escape the theme folders. "/" is the
	// portable separator, so these run everywhere.
	expectRejected("../secret.txt");
	expectRejected("subdir/../secret.txt");
	expectRejected("..");
#ifdef _WIN32
	expectRejected("..\\secret.txt");
#endif
}

TEST_F(UnitTest_FindFilePaths, plainRelativeNamesPassTheGuards) {
	// Sanity check: ordinary relative names (including the subfolders the game
	// legitimately uses, e.g. "shaders/core.vert") are NOT rejected by the guard.
	expectPassesGuard("index.html");
	expectPassesGuard("shaders/core.vert");
	expectPassesGuard("sounds/drum_bass.ogg");
	expectPassesGuard("a/b/c.txt");
	// An empty name is still rejected.
	expectRejected("");
}