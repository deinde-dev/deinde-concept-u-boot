// SPDX-License-Identifier: GPL-2.0+
/*
 * Emulated UFS host controller and device for sandbox
 *
 * This presents the UFSHCI register interface which drivers/ufs/ufs-uclass.c
 * expects, along with a device behind it, so that the real driver runs
 * unchanged: UIC commands, link startup, the transfer-request doorbell, NOP
 * and query requests, a power-mode change and SCSI commands for a single
 * logical unit. The unit's data is held in memory.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY UCLASS_UFS

#include <dm.h>
#include <log.h>
#include <malloc.h>
#include <mapmem.h>
#include <scsi.h>
#include <scsi_emul.h>
#include <asm/state.h>
#include <asm/test.h>
#include <asm/unaligned.h>
#include <linux/sizes.h>
#include "ufs.h"

/* size of the register window, which covers the crypto registers too */
#define SBU_REG_SIZE		UFSHCI_CRYPTO_REG_SPACE_SIZE

/* what the emulated unit reports */
#define SBU_BLOCK_SHIFT		9
#define SBU_BLOCK_SIZE		BIT(SBU_BLOCK_SHIFT)
#define SBU_DEFAULT_SIZE	SZ_1M

/* what the emulated link reports: two lanes, up to HS-G3 */
#define SBU_LANES		2
#define SBU_HS_GEAR		3

/* number of UniPro attributes the emulator remembers */
#define SBU_MAX_ATTRS		32

/* number of flags and attributes the device has, by IDN */
#define SBU_NUM_FLAGS		0x10
#define SBU_NUM_DEV_ATTRS	0x20

/* indices of the string descriptors */
enum {
	SBU_STR_MANUF,
	SBU_STR_PRODUCT,
	SBU_STR_SERIAL,
	SBU_STR_OEM,
	SBU_STR_COUNT,
};

static const char *const sbu_strings[SBU_STR_COUNT] = {
	[SBU_STR_MANUF]		= "SANDBOX",
	[SBU_STR_PRODUCT]	= "sandbox-ufs",
	[SBU_STR_SERIAL]	= "0123456789ab",
	[SBU_STR_OEM]		= "U-Boot",
};

/* JEDEC manufacturer ID the device reports, which is not a real one */
#define SBU_MANUF_ID		0x5342

/* additional sense codes for a CHECK CONDITION */
#define ASC_INVALID_OPCODE	0x20
#define ASC_LBA_OUT_OF_RANGE	0x21
#define ASC_LUN_NOT_SUPPORTED	0x25

/**
 * struct sbu_attr - A UniPro attribute set through DME_SET or DME_PEER_SET
 *
 * @sel: Attribute ID and selector, as passed in UIC argument 1
 * @peer: true for the device's attribute, false for the host's
 * @val: Value last set
 */
struct sbu_attr {
	u32 sel;
	bool peer;
	u32 val;
};

/**
 * struct sbu_priv - Private data for the emulated controller
 *
 * @regs: The emulated register window, which the driver reads and writes
 * @hce: Host Controller Enable, as last written
 * @is: Interrupt Status, whose bits are cleared by writing 1 to them
 * @ie: Interrupt Enable
 * @device_present: true once link startup has found the device
 * @upmcrs: UIC Power Mode Change Request Status
 * @utrl: Address of the transfer-request list
 * @utmrl: Address of the task-management request list
 * @uic_arg: UIC command arguments 1 to 3
 * @attr: UniPro attributes which have been set
 * @num_attrs: Number of entries in @attr
 * @flag: Device flags, by IDN
 * @dev_attr: Device attributes, by IDN
 * @info: State for the SCSI command emulator
 * @sbuf: Buffer for the SCSI emulator's small responses
 * @buf: The unit's data
 * @size: Size of @buf in bytes
 * @blocks: Size of @buf in blocks
 */
struct sbu_priv {
	void *regs;
	u32 hce;
	u32 is;
	u32 ie;
	bool device_present;
	u32 upmcrs;
	u64 utrl;
	u64 utmrl;
	u32 uic_arg[3];
	struct sbu_attr attr[SBU_MAX_ATTRS];
	int num_attrs;
	bool flag[SBU_NUM_FLAGS];
	u32 dev_attr[SBU_NUM_DEV_ATTRS];
	struct scsi_emul_info info;
	u8 sbuf[64];
	u8 *buf;
	int size;
	lbaint_t blocks;
};

/**
 * sbu_find_attr() - Find a UniPro attribute which has been set
 *
 * @priv: Private data
 * @sel: Attribute ID and selector
 * @peer: true for the device's attribute, false for the host's
 * Return: the attribute, or NULL if it has not been set
 */
static struct sbu_attr *sbu_find_attr(struct sbu_priv *priv, u32 sel,
				      bool peer)
{
	int i;

	for (i = 0; i < priv->num_attrs; i++) {
		struct sbu_attr *attr = &priv->attr[i];

		if (attr->sel == sel && attr->peer == peer)
			return attr;
	}

	return NULL;
}

/**
 * sbu_dme_get() - Get the value of a UniPro attribute
 *
 * What the link reports about itself is fixed; anything else reads back the
 * value last set, or zero
 *
 * @priv: Private data
 * @sel: Attribute ID and selector
 * @peer: true for the device's attribute, false for the host's
 * Return: value of the attribute
 */
static u32 sbu_dme_get(struct sbu_priv *priv, u32 sel, bool peer)
{
	struct sbu_attr *attr;

	switch (UIC_GET_ATTR_ID(sel)) {
	case PA_CONNECTEDTXDATALANES:
	case PA_CONNECTEDRXDATALANES:
		return SBU_LANES;
	case PA_MAXRXHSGEAR:
		return SBU_HS_GEAR;
	}
	attr = sbu_find_attr(priv, sel, peer);

	return attr ? attr->val : 0;
}

/**
 * sbu_dme_set() - Set the value of a UniPro attribute
 *
 * @priv: Private data
 * @sel: Attribute ID and selector
 * @peer: true for the device's attribute, false for the host's
 * @val: Value to set
 */
static void sbu_dme_set(struct sbu_priv *priv, u32 sel, bool peer, u32 val)
{
	struct sbu_attr *attr = sbu_find_attr(priv, sel, peer);

	if (!attr) {
		if (priv->num_attrs == SBU_MAX_ATTRS) {
			log_warning("too many UniPro attributes\n");
			return;
		}
		attr = &priv->attr[priv->num_attrs++];
		attr->sel = sel;
		attr->peer = peer;
	}
	attr->val = val;

	/* a new power mode takes effect at once, locally */
	if (!peer && UIC_GET_ATTR_ID(sel) == PA_PWRMODE) {
		priv->upmcrs = PWR_LOCAL;
		priv->is |= UIC_POWER_MODE;
	}
}

/**
 * sbu_uic_cmd() - Run a UIC command and signal its completion
 *
 * @priv: Private data
 * @cmd: Command opcode
 */
static void sbu_uic_cmd(struct sbu_priv *priv, uint cmd)
{
	u32 sel = priv->uic_arg[0];

	switch (cmd) {
	case UIC_CMD_DME_GET:
	case UIC_CMD_DME_PEER_GET:
		priv->uic_arg[2] = sbu_dme_get(priv, sel,
					       cmd == UIC_CMD_DME_PEER_GET);
		break;
	case UIC_CMD_DME_SET:
	case UIC_CMD_DME_PEER_SET:
		sbu_dme_set(priv, sel, cmd == UIC_CMD_DME_PEER_SET,
			    priv->uic_arg[2]);
		break;
	case UIC_CMD_DME_LINK_STARTUP:
		priv->device_present = true;
		break;
	case UIC_CMD_DME_ENABLE:
	case UIC_CMD_DME_RESET:
		break;
	default:
		log_debug("unsupported UIC command %x\n", cmd);
		priv->uic_arg[1] = UIC_CMD_RESULT_FAILURE;
		priv->is |= UIC_COMMAND_COMPL;
		return;
	}

	/* the result code goes in the low byte of argument 2 */
	priv->uic_arg[1] &= ~MASK_UIC_COMMAND_RESULT;
	priv->is |= UIC_COMMAND_COMPL;
}

/**
 * sbu_put_string() - Fill in a string descriptor
 *
 * The string is UTF-16 in big-endian order
 *
 * @desc: Buffer for the descriptor, QUERY_DESC_MAX_SIZE bytes
 * @str: String to put in it
 * Return: length of the descriptor
 */
static int sbu_put_string(u8 *desc, const char *str)
{
	int len = QUERY_DESC_HDR_SIZE;

	for (; *str && len + 2 <= QUERY_DESC_MAX_SIZE; str++, len += 2)
		put_unaligned_be16(*str, desc + len);

	return len;
}

/**
 * sbu_get_desc() - Fill in a descriptor
 *
 * Only the fields the driver reads are set; the rest of each descriptor is
 * zero but has the length the specification gives it
 *
 * @priv: Private data
 * @idn: Descriptor IDN
 * @index: Descriptor index
 * @desc: Buffer for the descriptor, QUERY_DESC_MAX_SIZE bytes
 * Return: length of the descriptor, or -ve if there is no such descriptor
 */
static int sbu_get_desc(struct sbu_priv *priv, uint idn, uint index, u8 *desc)
{
	int len;

	memset(desc, '\0', QUERY_DESC_MAX_SIZE);
	switch (idn) {
	case QUERY_DESC_IDN_DEVICE:
		len = QUERY_DESC_DEVICE_DEF_SIZE;
		desc[DEVICE_DESC_PARAM_NUM_LU] = 1;
		put_unaligned_be16(0x310, desc + DEVICE_DESC_PARAM_SPEC_VER);
		desc[DEVICE_DESC_PARAM_MANF_NAME] = SBU_STR_MANUF;
		desc[DEVICE_DESC_PARAM_PRDCT_NAME] = SBU_STR_PRODUCT;
		desc[DEVICE_DESC_PARAM_SN] = SBU_STR_SERIAL;
		desc[DEVICE_DESC_PARAM_OEM_ID] = SBU_STR_OEM;
		put_unaligned_be16(SBU_MANUF_ID,
				   desc + DEVICE_DESC_PARAM_MANF_ID);
		break;
	case QUERY_DESC_IDN_CONFIGURATION:
		len = QUERY_DESC_CONFIGURATION_DEF_SIZE;
		break;
	case QUERY_DESC_IDN_UNIT:
		len = QUERY_DESC_UNIT_DEF_SIZE;
		if (index)
			break;
		desc[0x2] = index;		/* bUnitIndex */
		desc[0x3] = 1;			/* bLUEnable */
		desc[0xa] = SBU_BLOCK_SHIFT;	/* bLogicalBlockSize */
		put_unaligned_be64(priv->blocks, desc + 0xb);
		break;
	case QUERY_DESC_IDN_INTERCONNECT:
		len = QUERY_DESC_INTERCONNECT_DEF_SIZE;
		break;
	case QUERY_DESC_IDN_STRING:
		if (index >= SBU_STR_COUNT)
			return -ENOENT;
		len = sbu_put_string(desc, sbu_strings[index]);
		break;
	case QUERY_DESC_IDN_GEOMETRY:
		len = QUERY_DESC_GEOMETRY_DEF_SIZE;
		break;
	case QUERY_DESC_IDN_POWER:
		len = QUERY_DESC_POWER_DEF_SIZE;
		break;
	case QUERY_DESC_IDN_HEALTH:
		len = QUERY_DESC_HEALTH_DEF_SIZE;
		break;
	default:
		return -ENOENT;
	}
	desc[QUERY_DESC_LENGTH_OFFSET] = len;
	desc[QUERY_DESC_DESC_TYPE_OFFSET] = idn;

	return len;
}

/**
 * sbu_query() - Handle a query request
 *
 * @priv: Private data
 * @req: Request UPIU
 * @rsp: Response UPIU to fill in, which has room for a descriptor after it
 */
static void sbu_query(struct sbu_priv *priv, const struct utp_upiu_req *req,
		      struct utp_upiu_rsp *rsp)
{
	const struct utp_upiu_query *qr = &req->qr;
	u8 *data = (u8 *)rsp + GENERAL_UPIU_REQUEST_SIZE;
	u8 result = QUERY_RESULT_SUCCESS;
	u32 value = 0;
	int len = 0;
	uint func;

	rsp->qr = *qr;
	switch (qr->opcode) {
	case UPIU_QUERY_OPCODE_READ_DESC:
		len = sbu_get_desc(priv, qr->idn, qr->index, data);
		if (len < 0) {
			result = QUERY_RESULT_INVALID_IDN;
			len = 0;
			break;
		}

		/* send no more than the driver has room for */
		len = min_t(int, len, be16_to_cpu(qr->length));
		break;
	case UPIU_QUERY_OPCODE_READ_FLAG:
	case UPIU_QUERY_OPCODE_SET_FLAG:
	case UPIU_QUERY_OPCODE_CLEAR_FLAG:
	case UPIU_QUERY_OPCODE_TOGGLE_FLAG:
		if (qr->idn >= SBU_NUM_FLAGS) {
			result = QUERY_RESULT_INVALID_IDN;
			break;
		}
		if (qr->opcode == UPIU_QUERY_OPCODE_SET_FLAG)
			priv->flag[qr->idn] = true;
		else if (qr->opcode == UPIU_QUERY_OPCODE_CLEAR_FLAG)
			priv->flag[qr->idn] = false;
		else if (qr->opcode == UPIU_QUERY_OPCODE_TOGGLE_FLAG)
			priv->flag[qr->idn] = !priv->flag[qr->idn];

		/* the device finishes initialising as soon as it is asked */
		priv->flag[QUERY_FLAG_IDN_FDEVICEINIT] = false;
		value = priv->flag[qr->idn];
		break;
	case UPIU_QUERY_OPCODE_READ_ATTR:
	case UPIU_QUERY_OPCODE_WRITE_ATTR:
		if (qr->idn >= SBU_NUM_DEV_ATTRS) {
			result = QUERY_RESULT_INVALID_IDN;
			break;
		}
		if (qr->opcode == UPIU_QUERY_OPCODE_WRITE_ATTR)
			priv->dev_attr[qr->idn] = be32_to_cpu(qr->value);
		value = priv->dev_attr[qr->idn];
		break;
	default:
		result = QUERY_RESULT_INVALID_OPCODE;
		break;
	}

	rsp->header.dword_0 = UPIU_HEADER_DWORD(UPIU_TRANSACTION_QUERY_RSP, 0, 0,
						be32_to_cpu(req->header.dword_0) &
						0xff);
	func = be32_to_cpu(req->header.dword_1) >> 16 & 0xff;
	rsp->header.dword_1 = UPIU_HEADER_DWORD(0, func, result, 0);
	rsp->header.dword_2 = UPIU_HEADER_DWORD(0, 0, len >> 8, len & 0xff);
	rsp->qr.length = cpu_to_be16(len);
	rsp->qr.value = cpu_to_be32(value);
}

/**
 * sbu_copy_prdt() - Copy data between a buffer and the driver's PRDT
 *
 * @prdt: First entry of the physical region description table
 * @entries: Number of entries
 * @buf: Buffer to copy to or from
 * @len: Number of bytes to copy
 * @to_host: true to copy from @buf into the regions, false to copy from the
 *	regions into @buf
 * Return: number of bytes copied
 */
static ulong sbu_copy_prdt(const struct ufshcd_sg_entry *prdt, int entries,
			   u8 *buf, ulong len, bool to_host)
{
	ulong done = 0;
	int i;

	for (i = 0; i < entries && done < len; i++) {
		const struct ufshcd_sg_entry *ent = &prdt[i];
		u64 addr = (u64)le32_to_cpu(ent->upper_addr) << 32 |
			le32_to_cpu(ent->base_addr);
		ulong size = (le32_to_cpu(ent->size) & GENMASK(17, 0)) + 1;
		void *ptr;

		size = min(size, len - done);
		ptr = nomap_sysmem(addr, size);
		if (to_host)
			memcpy(ptr, buf + done, size);
		else
			memcpy(buf + done, ptr, size);
		done += size;
	}

	return done;
}

/**
 * sbu_check_cond() - Report a CHECK CONDITION with sense data
 *
 * @rsp: Response UPIU to fill in
 * @key: Sense key
 * @asc: Additional sense code
 * Return: SCSI status to report
 */
static u8 sbu_check_cond(struct utp_upiu_rsp *rsp, u8 key, u8 asc)
{
	u8 *sense = rsp->sr.sense_data;

	sense[0] = 0x70;	/* current error, fixed format */
	sense[2] = key;
	sense[7] = RESPONSE_UPIU_SENSE_DATA_LENGTH - 8;
	sense[12] = asc;
	rsp->sr.sense_data_len = cpu_to_be16(RESPONSE_UPIU_SENSE_DATA_LENGTH);

	return S_CHECK_COND;
}

/**
 * sbu_scsi() - Handle a SCSI command for the logical unit
 *
 * @priv: Private data
 * @req: Request UPIU
 * @rsp: Response UPIU to fill in
 * @prdt: Physical region description table for the data
 * @entries: Number of entries in @prdt
 */
static void sbu_scsi(struct sbu_priv *priv, const struct utp_upiu_req *req,
		     struct utp_upiu_rsp *rsp,
		     const struct ufshcd_sg_entry *prdt, int entries)
{
	u32 dword_0 = be32_to_cpu(req->header.dword_0);
	ulong xfer_len = be32_to_cpu(req->sc.exp_data_transfer_len);
	struct scsi_emul_info *info = &priv->info;
	const u8 *cdb = req->sc.cdb;
	struct scsi_cmd cmd;
	uint lun = dword_0 >> 8 & 0xff;
	u8 status = S_GOOD;
	int ret;

	if (lun) {
		status = sbu_check_cond(rsp, SENSE_ILLEGAL_REQUEST,
					ASC_LUN_NOT_SUPPORTED);
		goto done;
	}

	/* the shared emulator does not know about REPORT LUNS */
	if (cdb[0] == SCSI_REPORT_LUNS) {
		u8 luns[16] = {};

		put_unaligned_be32(8, luns);	/* one LUN, which is 0 */
		sbu_copy_prdt(prdt, entries, luns,
			      min_t(ulong, xfer_len, sizeof(luns)), true);
		goto done;
	}

	memset(&cmd, '\0', sizeof(cmd));
	memcpy(cmd.cmd, cdb, UFS_CDB_SIZE);
	ret = sb_scsi_emul_command(info, &cmd, UFS_CDB_SIZE);
	if (ret == SCSI_EMUL_DO_READ || ret == SCSI_EMUL_DO_WRITE) {
		uint start = info->seek_block;
		uint count = ret == SCSI_EMUL_DO_READ ? info->read_len :
			info->write_len;
		u8 *ptr = priv->buf + (ulong)start * SBU_BLOCK_SIZE;

		if (start + count > priv->blocks) {
			status = sbu_check_cond(rsp, SENSE_ILLEGAL_REQUEST,
						ASC_LBA_OUT_OF_RANGE);
			goto done;
		}
		sbu_copy_prdt(prdt, entries, ptr,
			      min_t(ulong, xfer_len, info->buff_used),
			      ret == SCSI_EMUL_DO_READ);
	} else if (!ret) {
		sbu_copy_prdt(prdt, entries, info->buff,
			      min_t(ulong, xfer_len, info->buff_used), true);
	} else {
		status = sbu_check_cond(rsp, SENSE_ILLEGAL_REQUEST,
					ASC_INVALID_OPCODE);
	}

done:
	rsp->header.dword_0 = UPIU_HEADER_DWORD(UPIU_TRANSACTION_RESPONSE, 0,
						lun, dword_0 & 0xff);
	rsp->header.dword_1 = UPIU_HEADER_DWORD(UPIU_COMMAND_SET_TYPE_SCSI, 0, 0,
						status);
	if (status == S_CHECK_COND) {
		uint len = sizeof(rsp->sr.sense_data_len) +
			RESPONSE_UPIU_SENSE_DATA_LENGTH;

		rsp->header.dword_2 = UPIU_HEADER_DWORD(0, 0, len >> 8, len);
	}
}

/**
 * sbu_transfer() - Carry out the request in one slot of the transfer list
 *
 * @priv: Private data
 * @slot: Slot number
 */
static void sbu_transfer(struct sbu_priv *priv, uint slot)
{
	struct utp_transfer_req_desc *utrd;
	const struct ufshcd_sg_entry *prdt;
	const struct utp_upiu_req *req;
	struct utp_upiu_rsp *rsp;
	u64 ucd_addr;
	u8 *ucd;
	uint code;

	utrd = nomap_sysmem(priv->utrl + slot * sizeof(*utrd), sizeof(*utrd));
	ucd_addr = (u64)le32_to_cpu(utrd->command_desc_base_addr_hi) << 32 |
		le32_to_cpu(utrd->command_desc_base_addr_lo);
	ucd = nomap_sysmem(ucd_addr, sizeof(struct utp_transfer_cmd_desc));
	req = (struct utp_upiu_req *)ucd;
	rsp = (struct utp_upiu_rsp *)(ucd +
		le16_to_cpu(utrd->response_upiu_offset) * sizeof(u32));
	prdt = (struct ufshcd_sg_entry *)(ucd +
		le16_to_cpu(utrd->prd_table_offset) * sizeof(u32));

	memset(rsp, '\0', sizeof(*rsp));
	code = be32_to_cpu(req->header.dword_0) >> 24;
	switch (code) {
	case UPIU_TRANSACTION_NOP_OUT:
		rsp->header.dword_0 = UPIU_HEADER_DWORD(UPIU_TRANSACTION_NOP_IN,
							0, 0, 0);
		break;
	case UPIU_TRANSACTION_QUERY_REQ:
		sbu_query(priv, req, rsp);
		break;
	case UPIU_TRANSACTION_COMMAND:
		sbu_scsi(priv, req, rsp, prdt,
			 le16_to_cpu(utrd->prd_table_length));
		break;
	default:
		log_debug("unsupported UPIU transaction %x\n", code);
		rsp->header.dword_0 =
			UPIU_HEADER_DWORD(UPIU_TRANSACTION_REJECT_UPIU, 0, 0, 0);
		break;
	}

	/* the overall command status replaces the invalid value the driver set */
	utrd->header.dword_2 = cpu_to_le32(OCS_SUCCESS);
	priv->is |= UTP_TRANSFER_REQ_COMPL;
}

/**
 * sbu_status() - Work out the value of the Host Controller Status register
 *
 * @priv: Private data
 * Return: register value
 */
static u32 sbu_status(struct sbu_priv *priv)
{
	u32 val = 0;

	if (priv->hce & CONTROLLER_ENABLE) {
		val |= UFSHCD_STATUS_READY;
		val |= priv->upmcrs << 8;
	}
	if (priv->device_present)
		val |= DEVICE_PRESENT;

	return val;
}

static long sbu_read(void *ctx, const void *addr, enum sandboxio_size_t size)
{
	struct udevice *dev = ctx;
	struct sbu_priv *priv = dev_get_priv(dev);
	ulong offset = (ulong)addr - (ulong)priv->regs;

	switch (offset) {
	case REG_CONTROLLER_CAPABILITIES:
		/* one transfer slot and one task slot, both counted from 0 */
		return MASK_64_ADDRESSING_SUPPORT;
	case REG_UFS_VERSION:
		return UFSHCI_VERSION_31;
	case REG_INTERRUPT_STATUS:
		return priv->is;
	case REG_INTERRUPT_ENABLE:
		return priv->ie;
	case REG_CONTROLLER_STATUS:
		return sbu_status(priv);
	case REG_CONTROLLER_ENABLE:
		return priv->hce;
	case REG_UTP_TRANSFER_REQ_LIST_BASE_L:
		return lower_32_bits(priv->utrl);
	case REG_UTP_TRANSFER_REQ_LIST_BASE_H:
		return upper_32_bits(priv->utrl);
	case REG_UTP_TASK_REQ_LIST_BASE_L:
		return lower_32_bits(priv->utmrl);
	case REG_UTP_TASK_REQ_LIST_BASE_H:
		return upper_32_bits(priv->utmrl);
	case REG_UIC_COMMAND_ARG_1:
	case REG_UIC_COMMAND_ARG_2:
	case REG_UIC_COMMAND_ARG_3:
		return priv->uic_arg[(offset - REG_UIC_COMMAND_ARG_1) / 4];
	}

	/* the doorbell reads as clear, since every request finishes at once */
	return 0;
}

static void sbu_write(void *ctx, void *addr, unsigned int val,
		      enum sandboxio_size_t size)
{
	struct udevice *dev = ctx;
	struct sbu_priv *priv = dev_get_priv(dev);
	ulong offset = (ulong)addr - (ulong)priv->regs;

	switch (offset) {
	case REG_INTERRUPT_STATUS:
		priv->is &= ~val;
		break;
	case REG_INTERRUPT_ENABLE:
		priv->ie = val;
		break;
	case REG_CONTROLLER_ENABLE:
		priv->hce = val & CONTROLLER_ENABLE;

		/* disabling the controller resets the link */
		if (!priv->hce) {
			priv->device_present = false;
			priv->upmcrs = PWR_OK;
		}
		break;
	case REG_UTP_TRANSFER_REQ_LIST_BASE_L:
		priv->utrl = (priv->utrl & ~0xffffffffULL) | val;
		break;
	case REG_UTP_TRANSFER_REQ_LIST_BASE_H:
		priv->utrl = (priv->utrl & 0xffffffffULL) | ((u64)val << 32);
		break;
	case REG_UTP_TASK_REQ_LIST_BASE_L:
		priv->utmrl = (priv->utmrl & ~0xffffffffULL) | val;
		break;
	case REG_UTP_TASK_REQ_LIST_BASE_H:
		priv->utmrl = (priv->utmrl & 0xffffffffULL) | ((u64)val << 32);
		break;
	case REG_UTP_TRANSFER_REQ_DOOR_BELL:
		/* there is only the one slot */
		if (val & BIT(0))
			sbu_transfer(priv, 0);
		break;
	case REG_UIC_COMMAND_ARG_1:
	case REG_UIC_COMMAND_ARG_2:
	case REG_UIC_COMMAND_ARG_3:
		priv->uic_arg[(offset - REG_UIC_COMMAND_ARG_1) / 4] = val;
		break;
	case REG_UIC_COMMAND:
		sbu_uic_cmd(priv, val & COMMAND_OPCODE_MASK);
		break;
	}
}

static int sbu_init(struct ufs_hba *hba)
{
	struct sbu_priv *priv = dev_get_priv(hba->dev);

	/* the registers are emulated, so they are not at the 'reg' address */
	hba->mmio_base = priv->regs;

	return 0;
}

static struct ufs_hba_ops sbu_ops = {
	.init	= sbu_init,
};

static int sandbox_ufs_remove(struct udevice *dev);

static int sandbox_ufs_probe(struct udevice *dev)
{
	struct sbu_priv *priv = dev_get_priv(dev);
	struct scsi_emul_info *info = &priv->info;
	int ret;

	priv->regs = memalign(SZ_4K, SBU_REG_SIZE);
	if (!priv->regs)
		return log_msg_ret("sbr", -ENOMEM);
	memset(priv->regs, '\0', SBU_REG_SIZE);

	priv->size = dev_read_u32_default(dev, "sandbox,size",
					  SBU_DEFAULT_SIZE);
	priv->buf = calloc(1, priv->size);
	if (!priv->buf) {
		free(priv->regs);
		return log_msg_ret("sbd", -ENOMEM);
	}
	priv->blocks = priv->size >> SBU_BLOCK_SHIFT;

	info->buff = priv->sbuf;
	info->vendor = "SANDBOX";
	info->product = "UFS DISK";
	info->block_size = SBU_BLOCK_SIZE;
	info->file_size = priv->size;

	ret = sandbox_mmio_add(priv->regs, SBU_REG_SIZE, sbu_read, sbu_write,
			       dev);
	if (ret) {
		free(priv->buf);
		free(priv->regs);
		return log_msg_ret("sbm", ret);
	}

	/* let the real driver bring the controller and the device up */
	ret = ufshcd_probe(dev, &sbu_ops);
	if (ret) {
		sandbox_ufs_remove(dev);
		return log_msg_ret("sbp", ret);
	}

	return 0;
}

static int sandbox_ufs_remove(struct udevice *dev)
{
	struct sbu_priv *priv = dev_get_priv(dev);

	/*
	 * Leaving the region registered would shadow whatever the allocator
	 * hands out next, and the data would be lost each time a test
	 * rebuilds the device tree
	 */
	sandbox_mmio_remove(dev);
	free(priv->regs);
	priv->regs = NULL;
	free(priv->buf);
	priv->buf = NULL;

	return 0;
}

static const struct udevice_id sandbox_ufs_ids[] = {
	{ .compatible = "sandbox,ufs" },
	{ }
};

U_BOOT_DRIVER(sandbox_ufs) = {
	.name		= "sandbox_ufs",
	.id		= UCLASS_UFS,
	.of_match	= sandbox_ufs_ids,
	.probe		= sandbox_ufs_probe,
	.remove		= dm_remove_ptr(sandbox_ufs_remove),
	.priv_auto	= sizeof(struct sbu_priv),
};
