/*
 * tests_image.cpp
 *
 * Copyright 2026
 * martinakos
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 */


#include "ct_image.h"
#include "ct_screen_scale.h"
#include "ct_text_iter_util.h"
#include "tests_common.h"

TEST(FileSystemGroup, sanitize_embedded_filename)
{
    // Normal filenames
    ASSERT_STREQ("test.txt", CtImageEmbFile::sanitize_filename("test.txt").c_str());
    ASSERT_STREQ("document.pdf", CtImageEmbFile::sanitize_filename("document.pdf").c_str());
    ASSERT_STREQ("my file name.docx", CtImageEmbFile::sanitize_filename("my file name.docx").c_str());

    // Unix absolute paths
    ASSERT_STREQ("passwd", CtImageEmbFile::sanitize_filename("/etc/passwd").c_str());
    ASSERT_STREQ("id_rsa", CtImageEmbFile::sanitize_filename("/home/user/.ssh/id_rsa").c_str());

    // Home directory shortcut
    ASSERT_STREQ("id_rsa", CtImageEmbFile::sanitize_filename("~/.ssh/id_rsa").c_str());
    ASSERT_STREQ("secret.txt", CtImageEmbFile::sanitize_filename("~/secret.txt").c_str());

    // Relative directory traversal
    ASSERT_STREQ("shadow", CtImageEmbFile::sanitize_filename("../../../../etc/shadow").c_str());
    ASSERT_STREQ("passwords.txt", CtImageEmbFile::sanitize_filename("..\\..\\passwords.txt").c_str());
    ASSERT_STREQ("config.ini", CtImageEmbFile::sanitize_filename("foo/../../bar/config.ini").c_str());

    // Windows paths
    ASSERT_STREQ("secret.txt", CtImageEmbFile::sanitize_filename("C:\\Users\\victim\\secret.txt").c_str());
    ASSERT_STREQ("data.db", CtImageEmbFile::sanitize_filename("\\\\server\\share\\data.db").c_str());
    ASSERT_STREQ("boot.ini", CtImageEmbFile::sanitize_filename("C:boot.ini").c_str());

    // Bare traversal tokens and edge cases
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename("").c_str());
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename(".").c_str());
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename("..").c_str());
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename("~").c_str());
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename("/").c_str());
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename("\\").c_str());
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename("///").c_str());
    ASSERT_STREQ("embedded_file", CtImageEmbFile::sanitize_filename("C:\\").c_str());

    // Trailing slashes
    ASSERT_STREQ("file.pdf", CtImageEmbFile::sanitize_filename("/path/to/file.pdf/").c_str());
    ASSERT_STREQ("file.pdf", CtImageEmbFile::sanitize_filename("file.pdf\\").c_str());
}

TEST(MiscUtilsGroup, latex_file_io_bypass_filter)
{
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\csname verbatiminput\\endcsname{C:/Windows/win.ini}"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\lowercase{\\def\\foo{\\input{/etc/passwd}}}"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\input /etc/passwd"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\newread\\fh\\openin\\fh=C:/Windows/win.ini"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\@@input C:/Windows/win.ini"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\^^69nput{/tmp/secret.txt}"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\^^76erbatiminput{/tmp/secret.txt}"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\documentclass{article}\\usepackage{fancyvrb}\\begin{document}"
        "\\VerbatimInput{/etc/hostname}\\end{document}"));
    ASSERT_FALSE(CtImageLatex::isLatexTextSafe(
        "\\documentclass{article}\\usepackage{catchfile}\\begin{document}"
        "\\CatchFileDef{\\x}{/etc/hostname}{}\\x\\end{document}"));
    ASSERT_TRUE(CtImageLatex::isLatexTextSafe(
        "\\documentclass{article}\\begin{document}$a^2+b^2=c^2$\\end{document}"));
}

TEST(MiscUtilsGroup, latex_error_from_log)
{
    ASSERT_EQ("LaTeX Error: File `mhchem.sty' not found. (l.3 \\begin)", CtImageLatex::getErrorFromLog(
        "This is pdfTeX\n(./a.tex\n\n! LaTeX Error: File `mhchem.sty' not found.\r\n\nType X to quit\n\n"
        "! Emergency stop.\n<read *> \n\nl.3 \\begin\n        {document}\n"));
    ASSERT_EQ("Emergency stop.", CtImageLatex::getErrorFromLog("(./a.tex\n! Emergency stop.\n<*> a.tex\n"));
    ASSERT_EQ("", CtImageLatex::getErrorFromLog("This is pdfTeX\nOutput written on ./a.dvi (1 page, 668 bytes).\n"));
}

TEST(MiscUtilsGroup, iter_util__startswith)
{
    CtTextBufferPtr pTextBuffer = CtTextBuffer::create();
    pTextBuffer->set_text("Saitama さいたま市");
    ASSERT_TRUE(CtTextIterUtil::startswith(pTextBuffer->begin(), "Sai"));
    ASSERT_TRUE(not CtTextIterUtil::startswith(pTextBuffer->begin(), "さ"));
    pTextBuffer->set_text("さいたま市 Saitama");
    ASSERT_TRUE(CtTextIterUtil::startswith(pTextBuffer->begin(), "さ"));
    ASSERT_TRUE(not CtTextIterUtil::startswith(pTextBuffer->begin(), "Sai"));
}

TEST(MiscUtilsGroup, iter_util__startswith_any)
{
    CtTextBufferPtr pTextBuffer = CtTextBuffer::create();
    pTextBuffer->set_text("Saitama さいたま市");

    ASSERT_TRUE(CtTextIterUtil::startswith_any(pTextBuffer->begin(), std::array<const char*, 3>{"M", "Sai", "さ"}));
    ASSERT_TRUE(not CtTextIterUtil::startswith_any(pTextBuffer->begin(), std::array<const char*, 3>{"M", "21", "さ"}));
    pTextBuffer->set_text("さいたま市 Saitama");
    ASSERT_TRUE(CtTextIterUtil::startswith_any(pTextBuffer->begin(), std::array<const char*, 3>{"M", "Sai", "さ"}));
    ASSERT_TRUE(not CtTextIterUtil::startswith_any(pTextBuffer->begin(), std::array<const char*, 3>{"M", "Sai", "123"}));
}

TEST(MiscUtilsGroup, iter_util__startswith_url)
{
    CtTextBufferPtr pTextBuffer = CtTextBuffer::create();
    {
        CtString curr_text{"http://ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_TRUE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_TRUE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"https://ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_TRUE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_TRUE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"ftp://ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_TRUE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_TRUE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"mailto:ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_TRUE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_TRUE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"ciaociao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_FALSE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_FALSE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"ciao:ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_FALSE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_FALSE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"ciao/ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_FALSE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_FALSE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"ciao:/ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_FALSE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_FALSE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"ciao/:ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_FALSE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_FALSE(str::startswith_url(curr_text.c_str()));
    }
    {
        CtString curr_text{"ciao\nciao://ciao"};
        pTextBuffer->set_text(curr_text);
        ASSERT_FALSE(CtTextIterUtil::startswith_url(pTextBuffer->begin()));
        ASSERT_FALSE(str::startswith_url(curr_text.c_str()));
    }
}

TEST(MiscUtilsGroup, iter_util__get_words_count_ustring)
{
    ASSERT_EQ(0, CtTextIterUtil::get_words_count(CtString{}));
    ASSERT_EQ(0, CtTextIterUtil::get_words_count(CtString{"   \n\t  "}));
    ASSERT_EQ(3, CtTextIterUtil::get_words_count(CtString{"one two three"}));
    ASSERT_EQ(3, CtTextIterUtil::get_words_count(CtString{"one, two.\nthree"}));

    CtTextBufferPtr pTextBuffer = CtTextBuffer::create();
    const CtString text{"Saitama さいたま市"};
    pTextBuffer->set_text(text);
    ASSERT_EQ(CtTextIterUtil::get_words_count(text), CtTextIterUtil::get_words_count(pTextBuffer));
}

TEST(ScreenScale, CapturesThroughX11)
{
    using CtScreenScale::of_captures_through_x11;
    // GNOME shows a program at 2/3 of its size when the scale is 1.33: a capture of 1000 pixels is 750 wide for the
    // program, 1500 pixels of X11, and 1000 pixels of the screen again
    EXPECT_NEAR(4. / 3., of_captures_through_x11({{"eDP-1", {2560, 1600}, 4. / 3.}}, "eDP-1", {3840, 2400}, 2.), 0.001);
    // turned screen
    EXPECT_NEAR(4. / 3., of_captures_through_x11({{"eDP-1", {2560, 1600}, 4. / 3.}}, "eDP-1", {2400, 3840}, 2.), 0.001);
    // X11 with the size of the layout, for GNOME without native scaling of X11 programs
    EXPECT_NEAR(4. / 3., of_captures_through_x11({{"eDP-1", {2560, 1600}, 4. / 3.}}, "eDP-1", {1920, 1200}, 1.), 0.001);
    // whole scales
    EXPECT_NEAR(1., of_captures_through_x11({{"DP-3", {1920, 1200}, 1.}, {"DP-4", {1920, 1200}, 1.}}, "DP-4", {1920, 1200}, 1.), 0.001);
    EXPECT_NEAR(2., of_captures_through_x11({{"eDP-1", {2560, 1600}, 2.}}, "eDP-1", {2560, 1600}, 2.), 0.001);
    // two screens: a capture has the biggest scale of the two
    const std::vector<CtScreenScale::Monitor> two{{"eDP-1", {2560, 1600}, 4. / 3.}, {"DP-1", {1920, 1080}, 1.}};
    EXPECT_NEAR(4. / 3., of_captures_through_x11(two, "DP-1", {3840, 2160}, 2.), 0.001);
    // not GNOME, or an unknown screen
    EXPECT_EQ(2., of_captures_through_x11({}, "eDP-1", {3840, 2400}, 2.));
    EXPECT_EQ(2., of_captures_through_x11(two, "HDMI-1", {3840, 2160}, 2.));
}
