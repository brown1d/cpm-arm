/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common.h"
#include "../../cpm/arm_image.h"

static uint8_t image[2 * TK_INPUT];

static const char *run(const char *command)
{
    struct file_name output, input;
    uint32_t base;
    if (!parse_name(&command, &output) || !extension(&output, "ARM") || !take(&command, '=') ||
        !parse_name(&command, &input) || !extension(&input, "ARM") || !take(&command, ',') ||
        !numeric(&command, &base) || *command)
        return "use RELOC OUT.ARM=IN.ARM,0xADDRESS";
    struct bytes file;
    const char *error = read_file(&input, image, sizeof image, &file);
    if (error) return error;
    struct arm_image header;
    if (arm_image_header(file.data, file.size, &header) ||
        (!padding(file, header.file_bytes, TEXT_EOF) && !padding(file, header.file_bytes, 0)))
        return "invalid or truncated ARM image";
    if (header.version != ARM_RELOC_FORMAT) return "image has no relocation table";
    unsigned status = arm_image_relocate(image, &header, base);
    if (status == ARM_IMAGE_REGION || status == ARM_IMAGE_SIZE) return "placement outside TPA or misaligned";
    if (status) return "invalid relocation table";
    error = write_file(&output, (struct bytes){image, header.file_bytes}, true);
    if (!error) say("RELOC: image synced\r\n");
    return error;
}

void app_main(void *basepage)
{
    const char *error = run(utility_start(basepage));
    if (error) report("RELOC", error);
}
