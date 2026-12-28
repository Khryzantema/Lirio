#!/usr/bin/perl
use strict;
use warnings;

my $file = "fs/readdir.c";
open(my $in, "<", $file) or die "Erro ao abrir $file: $!";
local $/;
my $src = <$in>;
close($in);

if ($src =~ /lirio_get_hide_mode/) {
    print ">>> lirio_get_hide_mode já está presente em $file. Nada a fazer.\n";
    exit 0;
}

my $helpers = <<'C_CODE';
#include <linux/fs_struct.h>
#include <linux/path.h>
#include <linux/dcache.h>
#include <linux/cred.h>
#include <linux/user_namespace.h>

static int lirio_get_hide_mode(struct file *file)
{
	struct path root;
	bool is_host_tmpfs = false;
	bool is_root_dir = false;
	char buf[280];
	char *p;

	if (current_user_ns() != &init_user_ns)
		return 0;

	if (!file || !current->fs)
		return 0;

	get_fs_root(current->fs, &root);
	if (root.dentry && root.dentry->d_sb && root.dentry->d_sb->s_type &&
	    strcmp(root.dentry->d_sb->s_type->name, "tmpfs") == 0) {
		is_host_tmpfs = true;
		is_root_dir = path_equal(&file->f_path, &root);
	}
	path_put(&root);

	if (!is_host_tmpfs)
		return 0;

	if (is_root_dir)
		return 1;

	if (!IS_ROOT(file->f_path.dentry) && !IS_ROOT(file->f_path.dentry->d_parent)) {
		// Fast-path skip d_path for deeper non-root paths
	} else {
		p = d_path(&file->f_path, buf, sizeof(buf));
		if (!IS_ERR(p)) {
			if (strcmp(p, "/System") == 0)
				return 3;
			if (strncmp(p, "/Users/", 7) == 0 &&
			    p[7] != '\0' && strchr(p + 7, '/') == NULL)
				return 2;
		}
	}

	return 0;
}

static bool lirio_should_hide(int mode, const char *name, int namlen)
{
	struct item {
		const char *name;
		size_t len;
	};

	static const struct item root_hidden[] = {
		{ "bin", 3 }, { "sbin", 4 }, { "lib", 3 }, { "lib64", 5 }, { "usr", 3 }, { "etc", 3 }, { "var", 3 },
		{ "tmp", 3 }, { "run", 3 }, { "proc", 4 }, { "sys", 3 }, { "dev", 3 },
		{ "home", 4 }, { "root", 4 }, { "srv", 3 }, { ".hidden", 7 }
	};
	static const struct item user_hidden[] = {
		{ ".config", 7 }, { ".local", 6 }, { ".cache", 6 }
	};
	static const struct item system_hidden[] = {
		{ "bin", 3 }, { "sbin", 4 }, { "lib", 3 }, { "lib64", 5 }, { "libexec", 7 }, { "share", 5 }
	};
	int i;

	if (namlen <= 0)
		return false;

	if (mode == 1) {
		for (i = 0; i < ARRAY_SIZE(root_hidden); i++) {
			if (root_hidden[i].len == namlen &&
			    memcmp(name, root_hidden[i].name, namlen) == 0)
				return true;
		}
	} else if (mode == 2) {
		for (i = 0; i < ARRAY_SIZE(user_hidden); i++) {
			if (user_hidden[i].len == namlen &&
			    memcmp(name, user_hidden[i].name, namlen) == 0)
				return true;
		}
	} else if (mode == 3) {
		for (i = 0; i < ARRAY_SIZE(system_hidden); i++) {
			if (system_hidden[i].len == namlen &&
			    memcmp(name, system_hidden[i].name, namlen) == 0)
				return true;
		}
	}
	return false;
}
C_CODE

$src =~ s|(#include <linux/fs\.h>)|$1\n$helpers|
    or die "Falha ao injetar helpers em $file\n";

$src =~ s|(struct getdents_callback64 \{\s*struct dir_context ctx;)|$1\n\tint hide_mode;|
    or die "Falha ao alterar getdents_callback64 em $file\n";

$src =~ s|(struct getdents_callback64 \*buf =\s*container_of\(ctx, struct getdents_callback64, ctx\);)|$1\n\n\tif (buf->hide_mode && lirio_should_hide(buf->hide_mode, name, namlen))\n\t\treturn true;|
    or die "Falha ao alterar filldir64 em $file\n";

$src =~ s|(SYSCALL_DEFINE3\(getdents64,(?:(?!\n\}).)*?)(error = iterate_dir\(fd_file\(f\), &buf\.ctx\);)|$1buf.hide_mode = lirio_get_hide_mode(fd_file(f));\n\t$2|s
    or die "Falha ao alterar SYSCALL_DEFINE3(getdents64) em $file\n";

open(my $out, ">", $file) or die "Erro ao salvar $file: $!";
print $out $src;
close($out) or die "Erro ao fechar $file: $!";

print ">>> Patch lirio-hide aplicado com sucesso em $file\n";
