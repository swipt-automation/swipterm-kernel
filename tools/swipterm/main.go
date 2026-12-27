// SPDX-License-Identifier: GPL-2.0-only
package main

import (
	"io"
	"log"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"time"

	E "github.com/sagernet/sing/common/exceptions"
)

const (
	volumePath = "build/volume"
	outputPath = "build/kernel"
)

func main() {
	targets := os.Args[1:]
	if len(targets) == 0 {
		targets = []string{"arm64-apple-macos14.0", "arm64-apple-ios15.0", "arm64-apple-ios15.0-simulator"}
	}
	err := build(targets)
	if err != nil {
		log.Fatal(err)
	}
}

func build(targets []string) (err error) {
	// Netfilter builds both xt_HL.o and xt_hl.o. Source and output must preserve case.
	volume, err := filepath.Abs(volumePath)
	if err != nil {
		return err
	}
	err = os.MkdirAll(volume, 0o755)
	if err != nil {
		return err
	}
	if runtime.GOOS == "darwin" {
		image := volume + ".sparseimage"
		_, err = os.Stat(image)
		if os.IsNotExist(err) {
			err = run("hdiutil", "create", "-quiet", "-size", "12g", "-type", "SPARSE", "-fs", "Case-sensitive APFS", "-volname", "SwiptermKernel", image)
		}
		if err != nil {
			return err
		}
		err = run("hdiutil", "attach", "-quiet", "-nobrowse", "-mountpoint", volume, image)
		if err != nil {
			return err
		}
		defer func() {
			err = E.Errors(err, run("hdiutil", "detach", "-quiet", volume))
		}()
	}
	tree := tree{source: filepath.Join(volume, "linux")}
	tree.time, err = extractSource(tree.source)
	if err != nil {
		return err
	}
	for _, target := range targets {
		tree.output = filepath.Join(volume, target)
		err = tree.build(target, filepath.Join(outputPath, target))
		if err != nil {
			return E.Cause(err, "build kernel for ", target)
		}
	}
	return nil
}

func extractSource(source string) (time.Time, error) {
	seconds, err := exec.Command("git", "log", "-1", "--format=%ct").Output()
	if err != nil {
		return time.Time{}, E.Cause(err, "read commit time")
	}
	timestamp, err := strconv.ParseInt(strings.TrimSpace(string(seconds)), 10, 64)
	if err != nil {
		return time.Time{}, err
	}
	staging := source + ".next"
	err = os.RemoveAll(staging)
	if err != nil {
		return time.Time{}, err
	}
	err = os.MkdirAll(staging, 0o755)
	if err != nil {
		return time.Time{}, err
	}
	archive := exec.Command("git", "archive", "--format=tar", "HEAD:")
	archive.Dir = "../.."
	archive.Stderr = os.Stderr
	extract := exec.Command("tar", "-x", "-C", staging)
	extract.Stderr = os.Stderr
	extract.Stdin, err = archive.StdoutPipe()
	if err != nil {
		return time.Time{}, err
	}
	err = archive.Start()
	if err != nil {
		return time.Time{}, err
	}
	err = E.Errors(extract.Run(), archive.Wait())
	if err != nil {
		return time.Time{}, E.Cause(err, "extract source")
	}
	_, err = os.Stat(source)
	if os.IsNotExist(err) {
		return time.Unix(timestamp, 0), os.Rename(staging, source)
	}
	// Files that did not change keep their modification time, so that make only rebuilds the others.
	err = run("rsync", "-rlp", "--checksum", "--delete", staging+"/", source+"/")
	if err != nil {
		return time.Time{}, err
	}
	return time.Unix(timestamp, 0), os.RemoveAll(staging)
}

type tree struct {
	source string
	output string
	time   time.Time
}

func (t tree) build(target string, destination string) error {
	for _, goal := range []string{"container_defconfig", "vmlinux"} {
		err := run("gmake",
			"-C", t.source, "O="+t.output, "-s", "-j"+strconv.Itoa(runtime.NumCPU()),
			"ARCH=swipterm", "CLANG_TARGET_FLAGS_swipterm="+target,
			"CC=clang -Wno-incompatible-sysroot", "HOSTCC=clang",
			"KBUILD_BUILD_USER=swipterm", "KBUILD_BUILD_HOST=swipterm", "KBUILD_BUILD_VERSION=1",
			"KBUILD_BUILD_TIMESTAMP="+t.time.UTC().Format(time.UnixDate),
			"SOURCE_DATE_EPOCH="+strconv.FormatInt(t.time.Unix(), 10),
			goal)
		if err != nil {
			return err
		}
	}
	err := copyFile(filepath.Join(t.output, "vmlinux"), filepath.Join(destination, "vmlinux.a"))
	if err != nil {
		return err
	}
	err = copyFile(filepath.Join(t.source, "arch/swipterm/include/asm/host.h"), filepath.Join(destination, "asm/host.h"))
	if err != nil {
		return err
	}
	return t.packageModules(filepath.Join(destination, "modules.cpio"))
}

func run(name string, arguments ...string) error {
	command := exec.Command(name, arguments...)
	command.Stdout = os.Stdout
	command.Stderr = os.Stderr
	err := command.Run()
	if err != nil {
		return E.Cause(err, "run ", strings.Join(command.Args, " "))
	}
	return nil
}

func copyFile(source string, destination string) error {
	input, err := os.Open(source)
	if err != nil {
		return err
	}
	defer input.Close()
	err = os.MkdirAll(filepath.Dir(destination), 0o755)
	if err != nil {
		return err
	}
	output, err := os.Create(destination)
	if err != nil {
		return err
	}
	_, err = io.Copy(output, input)
	return E.Errors(err, output.Close())
}
