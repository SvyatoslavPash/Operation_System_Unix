#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/blkdev.h>
#include <linux/blk-mq.h>
#include <linux/highmem.h>

#define DRV_NAME "lab5"
#define DEVICE_NAME "lab5"
#define SECTOR_SHIFT 9

struct lab5_dev {
    struct blk_mq_tag_set tag_set;
    struct gendisk *disk;
    size_t size;
    int major;
};

static struct lab5_dev *lab5_device;

static const struct block_device_operations lab5_fops = {
    .owner = THIS_MODULE,
};

static blk_status_t lab5_queue_rq(struct blk_mq_hw_ctx *hctx,
                                  const struct blk_mq_queue_data *bd)
{
    struct request *rq = bd->rq;
    struct req_iterator iter;
    struct bio_vec bvec;
    char *buf;

    blk_mq_start_request(rq);

    if (req_op(rq) != REQ_OP_READ) {
        pr_err(DRV_NAME ": Запись не поддерживается!\n");
        return BLK_STS_IOERR;
    }

    rq_for_each_segment(bvec, rq, iter) {
        buf = kmap_local_page(bvec.bv_page) + bvec.bv_offset;
        memset(buf, 0, bvec.bv_len);
        kunmap_local(buf);
    }

    blk_mq_end_request(rq, BLK_STS_OK);
    return BLK_STS_OK;
}

static const struct blk_mq_ops lab5_mq_ops = {
    .queue_rq = lab5_queue_rq,
};

static int __init lab5_init(void)
{
    int ret;

    lab5_device = kzalloc(sizeof(struct lab5_dev), GFP_KERNEL);
    if (!lab5_device) {
        pr_err(DRV_NAME ": Не удалось выделить память\n");
        return -ENOMEM;
    }

    lab5_device->size = 16 * 1024 * 1024;

    lab5_device->major = register_blkdev(0, DEVICE_NAME);
    if (lab5_device->major < 0) {
        pr_err(DRV_NAME ": Не удалось зарегистрировать блочное устройство\n");
        ret = lab5_device->major;
        goto out_free_dev;
    }

    memset(&lab5_device->tag_set, 0, sizeof(lab5_device->tag_set));
    lab5_device->tag_set.ops = &lab5_mq_ops;
    lab5_device->tag_set.nr_hw_queues = 1;
    lab5_device->tag_set.queue_depth = 128;
    lab5_device->tag_set.numa_node = NUMA_NO_NODE;
    lab5_device->tag_set.cmd_size = 0;
    lab5_device->tag_set.driver_data = lab5_device;

    ret = blk_mq_alloc_tag_set(&lab5_device->tag_set);
    if (ret) {
        pr_err(DRV_NAME ": Ошибка blk_mq_alloc_tag_set: %d\n", ret);
        goto out_unregister_blkdev;
    }

    lab5_device->disk = blk_mq_alloc_disk(&lab5_device->tag_set, NULL, lab5_device);
    if (IS_ERR(lab5_device->disk)) {
        ret = PTR_ERR(lab5_device->disk);
        pr_err(DRV_NAME ": Ошибка blk_mq_alloc_disk: %d\n", ret);
        goto out_free_tag_set;
    }

    lab5_device->disk->major = lab5_device->major;
    lab5_device->disk->first_minor = 0;
    lab5_device->disk->minors = 1;
    lab5_device->disk->fops = &lab5_fops;
    strscpy(lab5_device->disk->disk_name, DEVICE_NAME, DISK_NAME_LEN);

    set_capacity(lab5_device->disk, lab5_device->size >> SECTOR_SHIFT);

    ret = add_disk(lab5_device->disk);
    if (ret) {
        pr_err(DRV_NAME ": Ошибка add_disk: %d\n", ret);
        goto out_put_disk;
    }

    pr_info(DRV_NAME ": Устройство /dev/%s успешно загружено (размер %zu байт)\n",
            DEVICE_NAME, lab5_device->size);
    return 0;

out_put_disk:
    put_disk(lab5_device->disk);
out_free_tag_set:
    blk_mq_free_tag_set(&lab5_device->tag_set);
out_unregister_blkdev:
    unregister_blkdev(lab5_device->major, DEVICE_NAME);
out_free_dev:
    kfree(lab5_device);
    return ret;
}

static void __exit lab5_exit(void)
{
    if (lab5_device) {
        del_gendisk(lab5_device->disk);
        put_disk(lab5_device->disk);
        blk_mq_free_tag_set(&lab5_device->tag_set);
        unregister_blkdev(lab5_device->major, DEVICE_NAME);
        kfree(lab5_device);
        pr_info(DRV_NAME ": Модуль выгружен\n");
    }
}

module_init(lab5_init);
module_exit(lab5_exit);

MODULE_LICENSE("GPL");
