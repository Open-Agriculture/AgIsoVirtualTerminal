/*******************************************************************************
** @file       version_storage_tests.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VersionStorage.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <system_error>
#include <vector>

using Bytes = std::vector<std::uint8_t>;
using Labels = std::vector<Bytes>;

const Bytes LABEL_7 = { 'M', 'y', 'P', 'o', 'o', 'l', '1' };
const Bytes LABEL_32(32, static_cast<std::uint8_t>('A'));

static Bytes join(const Bytes &first, const Bytes &second)
{
	Bytes retVal = first;
	retVal.insert(retVal.end(), second.begin(), second.end());
	return retVal;
}

// Versions saved by the current format: <label in hex>_<index>.iopx per component, plus its .iop copy.
// Each test gets a fresh folder, with a random name so two runs of the binary at once never share one.
class VersionStorageTests : public ::testing::Test
{
protected:
	void TearDown() override
	{
		std::error_code error;
		std::filesystem::remove_all(root, error);
	}

	Bytes read_file(const std::string &name) const
	{
		std::ifstream file(folder / name, std::ios::binary);
		return Bytes(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	bool file_exists(const std::string &name) const
	{
		std::error_code error;
		return std::filesystem::exists(folder / name, error);
	}

	void age_file(const std::string &name, std::chrono::hours age)
	{
		std::filesystem::last_write_time(folder / name, std::filesystem::file_time_type::clock::now() - age);
	}

	std::filesystem::path root = std::filesystem::path(testing::TempDir()) / ("agisovt_tests_" + std::to_string(std::random_device{}()));
	isobus::NAME clientNAME{ 0xA00082000F01ABCDULL };
	std::filesystem::path folder = root / "a00082000f01abcd";
	VersionStorage storage{ root, clientNAME };
};

TEST_F(VersionStorageTests, EmptyFolderHasNoLabels)
{
	EXPECT_TRUE(storage.get_labels(7).empty());
	EXPECT_TRUE(storage.load(LABEL_7).empty());
	EXPECT_TRUE(storage.remove_all(7));
}

TEST_F(VersionStorageTests, SaveCreatesFolderAndLoads)
{
	EXPECT_TRUE(storage.save({ 1, 2 }, LABEL_7));
	EXPECT_TRUE(storage.save({ 3 }, LABEL_7));

	EXPECT_EQ(Bytes({ 1, 2, 3 }), storage.load(LABEL_7));
	EXPECT_EQ(Labels({ LABEL_7 }), storage.get_labels(7));
	EXPECT_TRUE(storage.get_labels(32).empty());
}

TEST_F(VersionStorageTests, WritesHexLabelAndIndexNames)
{
	ASSERT_TRUE(storage.save({ 1, 2 }, LABEL_7));
	ASSERT_TRUE(storage.save({ 3 }, LABEL_7));

	EXPECT_TRUE(file_exists("4d79506f6f6c31_0.iopx"));
	EXPECT_TRUE(file_exists("4d79506f6f6c31_0.iop"));
	EXPECT_TRUE(file_exists("4d79506f6f6c31_1.iopx"));
	EXPECT_TRUE(file_exists("4d79506f6f6c31_1.iop"));
	EXPECT_EQ(join(LABEL_7, { 1, 2 }), read_file("4d79506f6f6c31_0.iopx"));
	EXPECT_EQ(Bytes({ 1, 2 }), read_file("4d79506f6f6c31_0.iop"));
}

TEST_F(VersionStorageTests, ListsLabelsOldestFirst)
{
	const Bytes older(7, static_cast<std::uint8_t>('z'));
	const Bytes newer(7, static_cast<std::uint8_t>('a'));
	ASSERT_TRUE(storage.save({ 1 }, older));
	ASSERT_TRUE(storage.save({ 2 }, newer));
	age_file("7a7a7a7a7a7a7a_0.iopx", std::chrono::hours(2));
	age_file("61616161616161_0.iopx", std::chrono::hours(1));

	EXPECT_EQ(Labels({ older, newer }), storage.get_labels(7));
}

TEST_F(VersionStorageTests, StoringALabelAgainMovesItToTheEnd)
{
	const Bytes first(7, static_cast<std::uint8_t>('a'));
	const Bytes second(7, static_cast<std::uint8_t>('z'));
	ASSERT_TRUE(storage.save({ 1 }, first));
	ASSERT_TRUE(storage.save({ 2 }, second));
	age_file("61616161616161_0.iopx", std::chrono::hours(2));
	age_file("7a7a7a7a7a7a7a_0.iopx", std::chrono::hours(1));

	ASSERT_TRUE(storage.remove(first));
	ASSERT_TRUE(storage.save({ 3 }, first));

	EXPECT_EQ(Labels({ second, first }), storage.get_labels(7));
}

TEST_F(VersionStorageTests, LoadsComponentsInIndexOrder)
{
	Bytes expected;

	for (std::uint8_t i = 0; i <= 10; i++)
	{
		ASSERT_TRUE(storage.save({ i }, LABEL_7));
		expected.push_back(i);
	}

	EXPECT_EQ(expected, storage.load(LABEL_7));
}

TEST_F(VersionStorageTests, MissingComponentIsNotLoadable)
{
	ASSERT_TRUE(storage.save({ 1 }, LABEL_7));
	ASSERT_TRUE(storage.save({ 2 }, LABEL_7));
	ASSERT_TRUE(storage.save({ 3 }, LABEL_7));
	std::filesystem::remove(folder / "4d79506f6f6c31_1.iopx");

	EXPECT_TRUE(storage.load(LABEL_7).empty());
	EXPECT_TRUE(storage.get_labels(7).empty());
}

TEST_F(VersionStorageTests, EmptyLabelIsNotSaved)
{
	EXPECT_FALSE(storage.save({ 1 }, {}));
	EXPECT_FALSE(std::filesystem::exists(folder));
}

TEST_F(VersionStorageTests, RemoveDeletesOneLabel)
{
	ASSERT_TRUE(storage.save({ 1 }, LABEL_7));
	ASSERT_TRUE(storage.save({ 2 }, LABEL_32));

	EXPECT_TRUE(storage.remove(LABEL_7));
	EXPECT_FALSE(file_exists("4d79506f6f6c31_0.iopx"));
	EXPECT_FALSE(file_exists("4d79506f6f6c31_0.iop"));
	EXPECT_EQ(Bytes({ 2 }), storage.load(LABEL_32));
	EXPECT_FALSE(storage.remove(LABEL_7));
}

TEST_F(VersionStorageTests, RemoveAllKeepsOtherLength)
{
	ASSERT_TRUE(storage.save({ 1 }, LABEL_7));
	ASSERT_TRUE(storage.save({ 2 }, LABEL_32));

	EXPECT_TRUE(storage.remove_all(7));
	EXPECT_TRUE(storage.get_labels(7).empty());
	EXPECT_EQ(Labels({ LABEL_32 }), storage.get_labels(32));
}

// Files left by releases before the current format, written by hand: object_pool_with_label_<N>.iopx (7-byte label)
// or .iopx32 (32-byte label), with an object_pool_<N>.iop copy. A version in one such file still loads. One spread over
// several files is retired instead, so its client uploads it again. Removing a version also deletes .iop copies whose
// .iopx is gone.
class LegacyVersionStorageTests : public VersionStorageTests
{
protected:
	void write_file(const std::string &name, const Bytes &bytes)
	{
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		std::ofstream file(folder / name, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	}
};

TEST_F(LegacyVersionStorageTests, SingleLegacyFileLoads)
{
	write_file("object_pool_with_label_0.iopx", join(LABEL_7, { 9, 8 }));

	EXPECT_EQ(Bytes({ 9, 8 }), storage.load(LABEL_7));
	EXPECT_EQ(Labels({ LABEL_7 }), storage.get_labels(7));
	EXPECT_TRUE(storage.get_retired_labels(7).empty());
}

TEST_F(LegacyVersionStorageTests, SeveralLegacyFilesAreRetired)
{
	write_file("object_pool_with_label_0.iopx", join(LABEL_7, { 1 }));
	write_file("object_pool_with_label_1.iopx", join(LABEL_7, { 2 }));

	EXPECT_TRUE(storage.get_labels(7).empty());
	EXPECT_EQ(Labels({ LABEL_7 }), storage.get_retired_labels(7));
	EXPECT_TRUE(storage.load(LABEL_7).empty());
}

TEST_F(LegacyVersionStorageTests, LegacyExtendedFileHas32ByteLabel)
{
	write_file("object_pool_with_label_0.iopx32", join(LABEL_32, { 5 }));

	EXPECT_EQ(Labels({ LABEL_32 }), storage.get_labels(32));
	EXPECT_EQ(Bytes({ 5 }), storage.load(LABEL_32));
}

TEST_F(LegacyVersionStorageTests, RemoveClearsOrphanedLegacyCopies)
{
	write_file("object_pool_3.iop", { 1 });
	ASSERT_TRUE(storage.save({ 2 }, LABEL_7));

	EXPECT_TRUE(storage.remove(LABEL_7));
	EXPECT_FALSE(file_exists("object_pool_3.iop"));
}

TEST(VersionStorageFolderNameTests, PadsToSixteenDigits)
{
	EXPECT_EQ("00000000000000ab", VersionStorage::get_client_folder_name(isobus::NAME(0xAB)));
}

TEST(VersionStorageFolderNameTests, UsesAllSixtyFourBits)
{
	EXPECT_EQ("ffffffffffffffff", VersionStorage::get_client_folder_name(isobus::NAME(0xFFFFFFFFFFFFFFFFULL)));
}
