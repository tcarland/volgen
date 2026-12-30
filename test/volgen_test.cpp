/**
  * @file volgen_test.cpp
  *
  * Unit and integration tests for VolGen, FileNode, and DirNode.
  *
  * Copyright (c) 2009-2026 Timothy C. Arland <tcarland@gmail.com>
  *
  * VolGen is free software: you can redistribute it and/or modify
  * it under the terms of the GNU General Public License as published by
  * the Free Software Foundation, either version 3 of the License, or
  * (at your option) any later version.
 **/
#define _VOLGEN_TEST_CPP_

#include <unistd.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "FileNode.hpp"
#include "DirNode.hpp"
#include "VolGen.h"

namespace fs = std::filesystem;
using namespace volgen;

// ----------------------------------------------------------------------
// Minimal Test Harness

static int g_passed = 0;
static int g_failed = 0;

#define TEST_ASSERT(cond, msg)                                              \
    do {                                                                    \
        if ( ! (cond) ) {                                                   \
            std::cerr << "  FAIL [" << __func__ << ":" << __LINE__ << "] "  \
                      << (msg) << std::endl;                                \
            return false;                                                   \
        }                                                                   \
    } while ( 0 )

#define RUN_TEST(fn)                                                        \
    do {                                                                    \
        std::cout << "[RUN ] " << #fn << std::endl;                         \
        if ( fn() ) {                                                       \
            ++g_passed;                                                     \
            std::cout << "[PASS] " << #fn << std::endl;                     \
        } else {                                                            \
            ++g_failed;                                                     \
            std::cout << "[FAIL] " << #fn << std::endl;                     \
        }                                                                   \
    } while ( 0 )


// ----------------------------------------------------------------------
// Helpers

static fs::path
makeTempDir ( const std::string & prefix )
{
    std::string tmpl = "/tmp/" + prefix + "_XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    char * created = ::mkdtemp(buf.data());
    if ( created == nullptr )
        return fs::path();
    return fs::path(created);
}


static bool
writeSizedFile ( const fs::path & filePath, size_t bytes )
{
    std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
    if ( ! ofs )
        return false;

    std::string chunk(4096, 'A');
    size_t remaining = bytes;
    while ( remaining > 0 )
    {
        size_t n = (remaining < chunk.size()) ? remaining : chunk.size();
        ofs.write(chunk.data(), static_cast<std::streamsize>(n));
        if ( ! ofs )
            return false;
        remaining -= n;
    }
    ofs.flush();
    return ofs.good();
}


struct CoutRedirect {
    std::streambuf     * orig;
    std::ostringstream   capture;

    CoutRedirect() : orig(std::cout.rdbuf(capture.rdbuf())) {}
    ~CoutRedirect() { std::cout.rdbuf(orig); }
};


// ----------------------------------------------------------------------
// Unit Tests

static bool
test_filenode_and_dirnode()
{
    FileNode f1("/a/b.txt", 1024, 4096);
    FileNode f2("/a/c.txt", 2048, 8192);
    FileNode f3("/a/b.txt", 9999, 9999);
    FileNode fl("/a/link.txt", 5000, 8192);
    fl.symlink = true;

    TEST_ASSERT(f1 < f2, "FileNode operator< should order by fileName");
    TEST_ASSERT(f1 == f3, "FileNode operator== should compare by fileName");
    TEST_ASSERT(! (f1 == f2), "Different FileNodes should not compare equal");
    TEST_ASSERT(f1.getFileName() == "/a/b.txt", "getFileName mismatch");
    TEST_ASSERT(f1.getFileSize() == 1024, "getFileSize mismatch");
    TEST_ASSERT(f1.getDiskSize() == 4096, "getDiskSize mismatch");
    TEST_ASSERT(f1.getBlockSize() == 4096, "getBlockSize mismatch");

    DirNode dn;
    TEST_ASSERT(dn.getFileCount() == 0, "Initial file count should be 0");
    TEST_ASSERT(dn.getDiskSize() == VOLGEN_NODESIZE, "Initial disk size should be VOLGEN_NODESIZE");

    dn.files.insert(f1);
    dn.files.insert(f2);
    dn.files.insert(fl);

    TEST_ASSERT(dn.getFileCount() == 3, "File count should include symlink entry");
    TEST_ASSERT(dn.getFileSize() == 3072, "getFileSize should exclude symlinks");
    TEST_ASSERT(dn.getDiskSize() == 4096 + 8192 + VOLGEN_NODESIZE,
                "getDiskSize should exclude symlinks and include dnodesz");
    TEST_ASSERT(dn.getPhySize() == dn.getDiskSize(), "getPhySize mismatch");
    TEST_ASSERT(dn.getBlockSize() == dn.getDiskSize(), "getBlockSize mismatch");

    dn.setNodeSize(8192);
    TEST_ASSERT(dn.getDiskSize() == 4096 + 8192 + 8192, "setNodeSize should update dnodesz");

    return true;
}


static bool
test_static_path_helpers()
{
    TEST_ASSERT(VolGen::GetVolumeName(0) == "Volume_01", "Volume_01 formatting");
    TEST_ASSERT(VolGen::GetVolumeName(9) == "Volume_10", "Volume_10 formatting");
    TEST_ASSERT(VolGen::GetVolumeName(99) == "Volume_100", "Volume_100 formatting");

    std::string cwd = VolGen::GetCurrentPath();
    TEST_ASSERT(! cwd.empty(), "GetCurrentPath should not be empty");
    TEST_ASSERT(cwd == fs::current_path().string(), "GetCurrentPath should match current_path");

    TEST_ASSERT(VolGen::GetFileName("/a/b/c.txt") == "c.txt", "GetFileName nested");
    TEST_ASSERT(VolGen::GetFileName("plain.txt") == "plain.txt", "GetFileName bare");
    TEST_ASSERT(VolGen::GetFileName("/a/b/") == "", "GetFileName trailing slash");

    TEST_ASSERT(VolGen::GetPathName("/a/b/c.txt") == "/a/b", "GetPathName nested");
    TEST_ASSERT(VolGen::GetPathName("a/b/c.txt") == "a/b", "GetPathName relative");
    TEST_ASSERT(VolGen::GetPathName("plain.txt") == "", "GetPathName bare");
    TEST_ASSERT(VolGen::GetPathName("/rootfile") == "", "GetPathName single leading slash");

    TEST_ASSERT(VolGen::GetRelativePath("/data/pub/sub/f.bin", "/data/pub") == "sub/f.bin",
                "GetRelativePath without trailing slash");
    TEST_ASSERT(VolGen::GetRelativePath("/data/pub/sub/f.bin", "/data/pub/") == "sub/f.bin",
                "GetRelativePath with trailing slash");
    TEST_ASSERT(VolGen::GetRelativePath("/other/f.bin", "/data/pub/very/long/path") == "/other/f.bin",
                "GetRelativePath non-matching shorter fqfn must not throw");

    return true;
}


static bool
test_getters_and_setters()
{
    VolGen vg("/tmp");
    TEST_ASSERT(vg.getVolumeSize() == VOLGEN_VOLUME_MB, "Default volume size");
    TEST_ASSERT(vg.getBlockSize() == VOLGEN_BLOCKSIZE, "Default block size");

    vg.setVolumeSize(2048);
    TEST_ASSERT(vg.getVolumeSize() == 2048, "Updated volume size");
    vg.setVolumeSize(0);
    TEST_ASSERT(vg.getVolumeSize() == 2048, "setVolumeSize(0) must be ignored");

    vg.setBlockSize(4096);
    TEST_ASSERT(vg.getBlockSize() == 4096, "Updated block size");

    vg.setDebug(true);
    vg.setDebug(false);

    return true;
}


static bool
test_read_nonexistent_and_empty_dir()
{
    VolGen bad("/tmp/volgen_definitely_does_not_exist_987654321");
    TEST_ASSERT(! bad.read(), "read() on nonexistent path should return false");
    TEST_ASSERT(bad.getDirSize("/tmp/volgen_definitely_does_not_exist_987654321") == 0,
                "getDirSize on missing node should return 0");

    fs::path emptyDir = makeTempDir("volgen_empty");
    TEST_ASSERT(! emptyDir.empty(), "Failed to create temp dir");

    VolGen vg(emptyDir.string());
    TEST_ASSERT(vg.read(), "read() on empty dir should return true");
    TEST_ASSERT(vg.getDirSize(emptyDir.string()) == VOLGEN_NODESIZE,
                "Empty dir size should equal VOLGEN_NODESIZE");

    {
        CoutRedirect redir;
        vg.displayTree();
        vg.createVolumes();
        vg.displayVolumes(true);
        TEST_ASSERT(redir.capture.str().find("Error locating path") == std::string::npos,
                    "Empty dir should not report Error locating path");
    }

    TEST_ASSERT(vg.getVolumes().size() == 1, "Empty dir creates 1 empty initial volume");
    TEST_ASSERT(vg.getVolumes().front()->items.empty(), "Empty dir volume should have 0 items");

    fs::remove_all(emptyDir);
    return true;
}


static bool
test_read_symlinks_and_no_loop()
{
    fs::path root = makeTempDir("volgen_symlink");
    TEST_ASSERT(! root.empty(), "Failed to create temp dir");

    fs::create_directory(root / "sub");
    TEST_ASSERT(writeSizedFile(root / "sub" / "real.bin", 65536), "write real.bin");
    fs::create_symlink(root / "sub" / "real.bin", root / "sub" / "link_to_file.bin");
    fs::create_symlink(root, root / "sub" / "cycle_to_root");
    fs::create_symlink(root / "does_not_exist", root / "sub" / "broken_link");

    VolGen vg(root.string());
    {
        CoutRedirect redir;
        TEST_ASSERT(vg.read(), "read() with symlinks and cycle should succeed");
    }

    uint64_t totalSz = vg.getDirSize(root.string());
    uint64_t subSz   = vg.getDirSize((root / "sub").string());
    TEST_ASSERT(subSz >= 65536 && subSz < 131072,
                "Symlink file should not be double-counted in DirNode::getDiskSize");
    TEST_ASSERT(totalSz >= subSz, "Root size should be >= sub size");

    fs::remove_all(root);
    return true;
}


static bool
test_reset_clears_tree_on_reread()
{
    fs::path root = makeTempDir("volgen_reset");
    TEST_ASSERT(! root.empty(), "Failed to create temp dir");

    fs::create_directory(root / "keep");
    fs::create_directory(root / "drop");
    TEST_ASSERT(writeSizedFile(root / "keep" / "a.bin", 32768), "write keep/a.bin");
    TEST_ASSERT(writeSizedFile(root / "drop" / "b.bin", 131072), "write drop/b.bin");

    VolGen vg(root.string());
    TEST_ASSERT(vg.read(), "First read()");
    uint64_t sizeBefore = vg.getDirSize(root.string());
    TEST_ASSERT(vg.getDirSize((root / "drop").string()) >= 131072, "drop dir should be present");

    fs::remove_all(root / "drop");
    TEST_ASSERT(vg.read(), "Second read() after deletion");
    uint64_t sizeAfter = vg.getDirSize(root.string());

    TEST_ASSERT(vg.getDirSize((root / "drop").string()) == 0,
                "Deleted dir should not remain in DirTree after reread");
    TEST_ASSERT(sizeAfter < sizeBefore, "Total size should shrink after deletion");

    fs::remove_all(root);
    return true;
}


static bool
test_sub_mb_packing_no_truncation()
{
    fs::path root = makeTempDir("volgen_submb");
    TEST_ASSERT(! root.empty(), "Failed to create temp dir");

    // 20 files x 128 KB = 2.5 MB; with 1 MB volume size this must span >= 3 volumes
    for ( int i = 0; i < 20; ++i )
    {
        std::ostringstream fname;
        fname << "small_" << (i < 10 ? "0" : "") << i << ".bin";
        TEST_ASSERT(writeSizedFile(root / fname.str(), 128 * 1024), "write small file");
    }

    VolGen vg(root.string());
    vg.setVolumeSize(1);
    TEST_ASSERT(vg.read(), "read() sub-MB files");
    vg.createVolumes();

    const VolumeList & vols = vg.getVolumes();
    TEST_ASSERT(vols.size() >= 3,
                "2.5 MB of sub-1MB files with 1 MB volumes must split into >= 3 volumes");

    size_t totalItems = 0;
    for ( const Volume * v : vols )
    {
        TEST_ASSERT(v->vtotal <= 95.001f, "Each volume vtotal should not exceed 95%");
        totalItems += v->items.size();
    }
    TEST_ASSERT(totalItems == 20, "All 20 small files must be assigned to volumes");

    fs::remove_all(root);
    return true;
}


static bool
test_deep_nested_split_and_generate()
{
    fs::path root   = makeTempDir("volgen_deep_src");
    fs::path outDir = makeTempDir("volgen_deep_out");
    TEST_ASSERT(! root.empty() && ! outDir.empty(), "Failed to create temp dirs");

    // Create a/b/c with 3 files of 600 KB each (~1.8 MB total).
    // With 1 MB volume size, a (>95%), a/b (>95%), and a/b/c (>95%) all split,
    // forcing generateVolumes() to create Volume_XX/a/b/c recursively!
    fs::create_directories(root / "a" / "b" / "c");
    TEST_ASSERT(writeSizedFile(root / "a" / "b" / "c" / "f1.bin", 600 * 1024), "write f1");
    TEST_ASSERT(writeSizedFile(root / "a" / "b" / "c" / "f2.bin", 600 * 1024), "write f2");
    TEST_ASSERT(writeSizedFile(root / "a" / "b" / "c" / "f3.bin", 600 * 1024), "write f3");

    VolGen vg(root.string());
    vg.setVolumeSize(1);
    TEST_ASSERT(vg.read(), "read() deep tree");

    {
        CoutRedirect redir;
        vg.createVolumes();
        vg.generateVolumes(outDir.string());
    }

    const VolumeList & vols = vg.getVolumes();
    TEST_ASSERT(vols.size() == 3, "Three 600 KB files in 1 MB volumes should produce 3 volumes");

    size_t verifiedLinks = 0;
    for ( const Volume * v : vols )
    {
        for ( const VolumeItem & item : v->items )
        {
            fs::path linkPath = outDir / v->name / item.name;
            TEST_ASSERT(fs::is_symlink(linkPath), "Generated volume item must be a symlink");
            TEST_ASSERT(fs::read_symlink(linkPath).string() == item.fullname,
                        "Symlink target must match item.fullname");
            TEST_ASSERT(fs::exists(linkPath), "Symlink target must exist");
            ++verifiedLinks;
        }
    }
    TEST_ASSERT(verifiedLinks == 3, "All 3 nested symlinks must be created and valid");

    fs::remove_all(root);
    fs::remove_all(outDir);
    return true;
}


static bool
test_oversized_file_skipped()
{
    fs::path root = makeTempDir("volgen_oversize");
    TEST_ASSERT(! root.empty(), "Failed to create temp dir");

    TEST_ASSERT(writeSizedFile(root / "huge.bin", 2 * 1024 * 1024), "write huge.bin");
    TEST_ASSERT(writeSizedFile(root / "tiny.bin", 64 * 1024), "write tiny.bin");

    VolGen vg(root.string());
    vg.setVolumeSize(1);
    TEST_ASSERT(vg.read(), "read() oversized test dir");

    CoutRedirect redir;
    vg.createVolumes();

    TEST_ASSERT(redir.capture.str().find("WARNING: File is larger than volume size") != std::string::npos,
                "Expected warning for oversized file");
    TEST_ASSERT(vg.getVolumes().size() == 1, "Only 1 volume expected");
    TEST_ASSERT(vg.getVolumes().front()->items.size() == 1, "Only tiny.bin should be packed");
    TEST_ASSERT(vg.getVolumes().front()->items.front().name == "tiny.bin",
                "Packed item should be tiny.bin");

    fs::remove_all(root);
    return true;
}


static bool
test_display_tree_and_volumes()
{
    fs::path root = makeTempDir("volgen_display");
    TEST_ASSERT(! root.empty(), "Failed to create temp dir");

    fs::create_directory(root / "dir1");
    TEST_ASSERT(writeSizedFile(root / "dir1" / "data.bin", 256 * 1024), "write data.bin");

    VolGen vg(root.string());
    vg.setVolumeSize(10);
    TEST_ASSERT(vg.read(), "read() display dir");

    CoutRedirect redir;
    vg.displayTree();
    vg.createVolumes();
    vg.displayVolumes(false);
    vg.displayVolumes(true);

    std::string out = redir.capture.str();
    TEST_ASSERT(out.find("Size (Kb)") != std::string::npos, "displayTree header missing");
    TEST_ASSERT(out.find("Number of volumes = 1") != std::string::npos, "displayVolumes summary missing");
    TEST_ASSERT(out.find("Volume_01") != std::string::npos, "Volume_01 missing");
    TEST_ASSERT(out.find("dir1") != std::string::npos, "dir1 item missing in detailed view");

    fs::remove_all(root);
    return true;
}


static bool
test_integration_data01_pub()
{
    const std::string pubPath = "/data01/pub";
    if ( ! fs::exists(pubPath) || ! fs::is_directory(pubPath) ) {
        std::cout << "  [SKIP] " << pubPath << " not available" << std::endl;
        return true;
    }

    fs::path outDir = makeTempDir("volgen_pub_out");
    TEST_ASSERT(! outDir.empty(), "Failed to create temp output dir");

    VolGen vg(pubPath);
    vg.setVolumeSize(1000);
    TEST_ASSERT(vg.read(), "read() on /data01/pub failed");

    uint64_t totalBytes = vg.getDirSize(pubPath);
    TEST_ASSERT(totalBytes > 0, "/data01/pub total size should be > 0");

    {
        CoutRedirect redir;
        vg.displayTree();
        vg.createVolumes();
        vg.displayVolumes(true);
        vg.generateVolumes(outDir.string());
    }

    const VolumeList & vols = vg.getVolumes();
    TEST_ASSERT(vols.size() > 1, "/data01/pub at 1000 MB should produce multiple volumes");

    size_t linkCount = 0;
    for ( const Volume * v : vols )
    {
        TEST_ASSERT(v->vtotal <= 95.001f, "Volume vtotal exceeded 95%");
        for ( const VolumeItem & item : v->items )
        {
            fs::path linkPath = outDir / v->name / item.name;
            TEST_ASSERT(fs::is_symlink(linkPath), "Expected symlink for /data01/pub item");
            TEST_ASSERT(fs::exists(linkPath), "Generated symlink does not resolve to existing target");
            ++linkCount;
        }
    }
    TEST_ASSERT(linkCount > 0, "Expected at least one symlink generated for /data01/pub");

    fs::remove_all(outDir);
    return true;
}


// ----------------------------------------------------------------------

int main()
{
    RUN_TEST(test_filenode_and_dirnode);
    RUN_TEST(test_static_path_helpers);
    RUN_TEST(test_getters_and_setters);
    RUN_TEST(test_read_nonexistent_and_empty_dir);
    RUN_TEST(test_read_symlinks_and_no_loop);
    RUN_TEST(test_reset_clears_tree_on_reread);
    RUN_TEST(test_sub_mb_packing_no_truncation);
    RUN_TEST(test_deep_nested_split_and_generate);
    RUN_TEST(test_oversized_file_skipped);
    RUN_TEST(test_display_tree_and_volumes);
    RUN_TEST(test_integration_data01_pub);

    std::cout << std::endl
              << "Summary: " << g_passed << " passed, " << g_failed << " failed."
              << std::endl;

    return (g_failed == 0) ? 0 : 1;
}
