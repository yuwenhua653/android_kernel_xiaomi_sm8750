/* SPDX-License-Identifier: GPL-2.0-only */
#define CONFIG_DEBUG_FS 1
#define MAX_ERRNO 4095
#define __user
#define THIS_MODULE NULL
#define struct_size(p, m, n) (sizeof(*(p)) + sizeof((p)->m[0]) * (n))
typedef long long loff_t_mock;
#define loff_t loff_t_mock
struct list_head { struct list_head *next, *prev; };
#define LIST_HEAD(h) struct list_head h = { &h, &h }
static void list_add_tail(struct list_head *n, struct list_head *h) {
	n->prev = h->prev; n->next = h; h->prev->next = n; h->prev = n;
}
static void list_del(struct list_head *n) { n->next->prev = n->prev; n->prev->next = n->next; }
static void list_move_tail(struct list_head *n, struct list_head *h) {
	list_del(n); list_add_tail(n, h);
}
#define group_entry(link) ((struct mca_debugfs_group *)((char *)(link) - offsetof(struct mca_debugfs_group, node)))
#define list_for_each_entry_safe(p, n, h, m) \
	for ((p) = group_entry((h)->next), (n) = group_entry((p)->m.next); \
	     &(p)->m != (h); (p) = (n), (n) = group_entry((n)->m.next))
struct seq_file { void *private; size_t bytes; };
struct inode { void *i_private; };
struct file { void *private_data; };
struct file_operations {
	void *owner;
	int (*open)(struct inode *, struct file *);
	ssize_t (*read)(struct file *, char *, size_t, loff_t *);
	ssize_t (*write)(struct file *, const char *, size_t, loff_t *);
	int (*release)(struct inode *, struct file *);
};
#define seq_read NULL
#define single_release NULL
static int single_open(struct file *f, int (*show)(struct seq_file *, void *), void *p) {
	(void)f; (void)show; (void)p; return 0;
}
static int seq_write(struct seq_file *seq, const void *p, size_t n) {
	assert(p && n <= PAGE_SIZE); seq->bytes += n; return 0;
}
struct mca_debugfs_attr_info {
	const char *file;
	unsigned int mode;
	int debugfs_attr_name;
	ssize_t (*show)(void *, char *);
	ssize_t (*store)(void *, const char *, size_t);
};
struct mca_debugfs_attr_data { struct mca_debugfs_attr_info *attr_info; void *private; };
static int allocations, fail_alloc;
static void *kzalloc(size_t n, int flags) {
	void *p; (void)flags;
	if (fail_alloc) return NULL;
	p = calloc(1, n); assert(p); allocations++; return p;
}
static char *memdup_user_nul(const char *src, size_t n) {
	char *p;
	if (!src) return ERR_PTR(-EFAULT);
	p = kzalloc(n + 1, 0);
	if (!p) return ERR_PTR(-ENOMEM);
	memcpy(p, src, n); return p;
}
static void kfree(void *p) { if (p) { assert(allocations > 0); allocations--; free(p); } }

struct dentry {
	const char *name;
	size_t count;
	struct mca_debugfs_attr_data *files[4];
};
static struct dentry dirs[4], root;
static int fail_file, null_file;
static struct dentry *debugfs_create_dir(const char *name, struct dentry *parent) {
	struct dentry *unused = NULL; int i;
	assert(parent == &root);
	for (i = 0; i < ARRAY_SIZE(dirs); i++) {
		if (dirs[i].name && !strcmp(dirs[i].name, name)) return ERR_PTR(-EEXIST);
		if (!dirs[i].name) unused = &dirs[i];
	}
	assert(unused); unused->name = name; return unused;
}
static struct dentry *debugfs_create_file(const char *name, unsigned int mode,
		struct dentry *dir, void *priv, const struct file_operations *ops) {
	assert(name && mode && dir->name && priv && ops->open);
	if (fail_file && dir->count == (size_t)fail_file - 1)
		return null_file ? NULL : ERR_PTR(-EIO);
	assert(dir->count < ARRAY_SIZE(dir->files));
	dir->files[dir->count++] = priv;
	return dir;
}
static void debugfs_remove_recursive(struct dentry *dir) {
	size_t i;
	assert(dir && dir->name && !mutex_depth);
	/* File metadata and callback owner must still exist while removal drains. */
	for (i = 0; i < dir->count; i++) {
		assert(dir->files[i]->attr_info->file);
		assert(dir->files[i]->private);
	}
	memset(dir, 0, sizeof(*dir));
}

/* PRODUCTION */
static ssize_t callback_result;
static ssize_t show(void *priv, char *buf) {
	(void)priv; buf[0] = 'x'; return callback_result;
}
static ssize_t store(void *priv, const char *buf, size_t size) {
	(void)priv; assert(!buf[size]); return callback_result;
}
int main(void) {
	struct mca_debugfs_attr_info attrs[] = {
		{ "data", 0600, 0, show, store }, { "count", 0600, 0, show, store }
	};
	struct mca_debugfs_attr_data one = { attrs, &root };
	struct seq_file seq = { &one, 0 };
	struct file f = { &seq };
	int a, b, i, j;
	g_mca_dbg_dir = ERR_PTR(-ENODEV);
	assert(mca_debugfs_create_group("a", attrs, 2, &a) == -ENODEV);
	g_mca_dbg_dir = &root;
	fail_alloc = 1;
	assert(mca_debugfs_create_group("a", attrs, 2, &a) == -ENOMEM);
	fail_alloc = 0;
	for (i = 1; i <= 2; i++) {
		for (j = 0; j <= 1; j++) {
			fail_file = i; null_file = j;
			assert(mca_debugfs_create_group("a", attrs, 2, &a) ==
			       (j ? -ENOMEM : -EIO));
			assert(!allocations);
		}
	}
	fail_file = 0;
	assert(!mca_debugfs_create_group("a", attrs, 2, &a));
	assert(mca_debugfs_create_group("a", attrs, 2, &b) == -EEXIST);
	mca_debugfs_remove_groups(&b);
	mca_debugfs_remove_groups(NULL);
	assert(allocations == 1);
	assert(!mca_debugfs_create_group("b", attrs, 2, &a));
	assert(!mca_debugfs_create_group("c", attrs, 2, &b));
	mca_debugfs_remove_groups(&a);
	mca_debugfs_remove_groups(&a);
	assert(allocations == 1);
	assert(!mca_debugfs_create_group("a", attrs, 2, &a));
	mca_debugfs_cleanup_groups(NULL);
	assert(!allocations);

	callback_result = -EIO;
	assert(mca_debugfs_template_show(&seq, NULL) == -EIO && !seq.bytes);
	callback_result = PAGE_SIZE + 1;
	assert(mca_debugfs_template_show(&seq, NULL) == -EOVERFLOW && !seq.bytes);
	callback_result = 1;
	assert(!mca_debugfs_template_show(&seq, NULL) && seq.bytes == 1);
	assert(mca_debugfs_template_write(&f, "x", 1, NULL) == 1);
	assert(mca_debugfs_template_write(&f, NULL, 1, NULL) == -EFAULT);
	assert(mca_debugfs_template_write(&f, "x", PAGE_SIZE, NULL) == -E2BIG);
	callback_result = 2;
	assert(mca_debugfs_template_write(&f, "x", 1, NULL) == -EOVERFLOW);
	assert(!allocations);
	puts("PASS: debugfs creation rollback, duplicate ownership, release and I/O");
	return 0;
}
