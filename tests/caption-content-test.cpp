#include "caption-content.h"

#include <exiv2/exiv2.hpp>

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

int failures = 0;

void expect(const char *name, const std::string &actual, const std::string &expected)
{
	if (actual == expected)
		return;
	std::cerr << name << ": expected [" << expected << "], got [" << actual << "]\n";
	++failures;
}

void write(const std::filesystem::path &path, const std::string &text)
{
	std::ofstream(path, std::ios::binary) << text;
}

bool throws(const CaptionConfig &config, const std::filesystem::path &image)
{
	try {
		resolve_caption(config, image);
	} catch (const std::exception &) {
		return true;
	}
	return false;
}

void test_filename()
{
	CaptionConfig config;
	config.separator = " - ";
	expect("before separator", resolve_caption(config, "Bluey - Bandit.png"), "Bluey");
	expect("separator missing", resolve_caption(config, "Bluey.png"), "Bluey");
	config.filename_part = FilenamePart::After;
	expect("after separator", resolve_caption(config, "Bluey - Bandit.png"), "Bandit");
	config.filename_part = FilenamePart::Whole;
	expect("whole filename", resolve_caption(config, "Bluey - Bandit.png"), "Bluey - Bandit");
	expect("no image", resolve_caption(config, {}), "");
}

void test_regex()
{
	CaptionConfig config;
	config.mode = CaptionMode::Regex;
	config.pattern = "^(?<artist>.+?) - (?<title>.+)$";
	config.format = "{title} by {artist}";
	expect("named groups", resolve_caption(config, "Ada - Sunrise.jpg"), "Sunrise by Ada");
	expect("no match", resolve_caption(config, "Sunrise.jpg"), "");
	config.pattern = "(";
	expect("invalid regex is reported", throws(config, "Ada.jpg") ? "yes" : "no", "yes");
}

void test_sidecar(const std::filesystem::path &folder)
{
	CaptionConfig config;
	config.mode = CaptionMode::Sidecar;
	write(folder / "photo.txt", "\xEF\xBB\xBFLine one\r\nLine two\r\n");
	expect("sidecar", resolve_caption(config, folder / "photo.jpg"), "Line one\nLine two");
	expect("sidecar missing", resolve_caption(config, folder / "other.jpg"), "");

	write(folder / "long.txt", std::string(200000, 'a'));
	expect("long sidecar is cut off", resolve_caption(config, folder / "long.jpg"), std::string(8192, 'a'));
	// The limit falls inside the two-byte character, so all of it is dropped.
	write(folder / "accent.txt", std::string(8191, 'a') + "\xC3\xA9");
	expect("cut keeps UTF-8 whole", resolve_caption(config, folder / "accent.jpg"), std::string(8191, 'a'));

	// Creating links needs extra rights on some Windows machines, so skip if refused.
	std::error_code error;
	std::filesystem::create_symlink(folder / "photo.txt", folder / "linked.txt", error);
	if (!error)
		expect("linked sidecar is ignored", resolve_caption(config, folder / "linked.jpg"), "");
}

void test_index(const std::filesystem::path &folder)
{
	CaptionConfig config;
	config.mode = CaptionMode::TextIndex;
	config.index = (folder / "captions.txt").u8string();
	write(folder / "captions.txt", "SUNRISE.JPG\tFirst\nsunrise.jpg\tSecond\nboat.jpg\tAny boat\nsummer\\boat.jpg\tSummer boat\n");
	expect("index ignores case, first line wins", resolve_caption(config, folder / "sunrise.jpg"), "First");
	expect("index relative path wins", resolve_caption(config, folder / "summer" / "boat.jpg"), "Summer boat");
	expect("index bare filename", resolve_caption(config, folder / "winter" / "boat.jpg"), "Any boat");
	expect("index not listed", resolve_caption(config, folder / "other.jpg"), "");

	write(folder / "captions.txt", "big.jpg\t" + std::string(200000, 'b') + "\nnext.jpg\tStill found\n");
	expect("long index line is cut off", resolve_caption(config, folder / "big.jpg"), std::string(8192, 'b'));
	expect("line after a long one", resolve_caption(config, folder / "next.jpg"), "Still found");
}

void test_metadata(const std::filesystem::path &folder)
{
	const auto path = folder / "iptc.jpg";
	auto image = Exiv2::ImageFactory::create(Exiv2::ImageType::jpeg, path.string());
	Exiv2::IptcData iptc;
	for (const auto *keyword : {"sea", "sunset"}) {
		Exiv2::StringValue value{std::string(keyword)};
		iptc.add(Exiv2::IptcKey("Iptc.Application2.Keywords"), &value);
	}
	image->setIptcData(iptc);
	image->writeMetadata();
	image.reset();
	CaptionConfig config;
	config.mode = CaptionMode::Metadata;
	config.format = "{tags}";
	expect("all IPTC keywords", resolve_caption(config, path), "sea, sunset");
	config.format = "[{TITLE}]{tags}";
	expect("missing field is blank", resolve_caption(config, path), "[]sea, sunset");
#ifdef _WIN32
	const auto large = folder / std::filesystem::u8path("caf\xC3\xA9.jpg");
	write(large, "x");
	std::filesystem::resize_file(large, 64 * 1024 * 1024 + 1);
	expect("large file on a non-ASCII path is reported", throws(config, large) ? "yes" : "no", "yes");
#endif
}

} // namespace

int main()
{
	const auto folder = std::filesystem::temp_directory_path() / "slideshow-caption-test";
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	try {
		test_filename();
		test_regex();
		test_sidecar(folder);
		test_index(folder);
		test_metadata(folder);
	} catch (const std::exception &error) {
		std::cerr << "Unexpected error: " << error.what() << '\n';
		++failures;
	}
	std::filesystem::remove_all(folder);
	return failures ? 1 : 0;
}
