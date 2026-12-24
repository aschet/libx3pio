// Smooth an x3p file with OpenCV.

#include <x3pio/x3pio.h>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <cstddef>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{

using Reader = std::unique_ptr<x3pio_reader, decltype(&x3pio_reader_close)>;
using Writer = std::unique_ptr<x3pio_writer, decltype(&x3pio_writer_close)>;

void check(x3pio_status status, const char *message)
{
    if (status != X3PIO_OK)
    {
        throw std::runtime_error(std::string(x3pio_status_string(status)) + ": "
                                 + message);
    }
}

Reader open_reader(const char *path)
{
    x3pio_reader *opened = nullptr;
    const char *message = nullptr;
    check(x3pio_open_file(path, nullptr, &opened, &message), message);
    return Reader{opened, x3pio_reader_close};
}

Writer create_writer(const char *path, const x3pio_info &info)
{
    x3pio_writer *created = nullptr;
    const char *message = nullptr;
    check(x3pio_create_file(path, &info, nullptr, &created, &message), message);
    return Writer{created, x3pio_writer_close};
}

// The description of one layer of the surface as float metres, with the
// transformation and the metadata of the source. The metadata belongs to the
// reader, which must therefore stay open while the writer is created.
x3pio_info float_surface(const x3pio_reader *reader)
{
    x3pio_info info = *x3pio_reader_info(reader);
    info.size[2] = 1;
    info.axes[2].incremental = false;
    info.axes[2].type = X3PIO_FLOAT;
    info.axes[2].increment = 1.0;
    return info;
}

// An image counts its rows from the top and a surface from y = 0. The channel
// has a negative stride along v and begins at the last row, so the first row of
// the file is the last row in memory and no copy is created. The stride is the
// step of the image, so that an image that is not continuous, such as a region
// of interest, is used as it is.
template <typename Channel, typename Image> Channel bottom_up(Image &image)
{
    Channel channel{};
    channel.data = image.ptr(image.rows - 1);
    channel.type = X3PIO_FLOAT;
    channel.stride[1] = -static_cast<std::ptrdiff_t>(image.step);
    return channel;
}

// The z coordinates of the first layer into an image of its size.
void read_layer(x3pio_reader *reader, cv::Mat &heights)
{
    const x3pio_info *info = x3pio_reader_info(reader);
    x3pio_buffers into{};
    into.z = bottom_up<x3pio_channel>(heights);
    const x3pio_region layer{{0, 0, 0}, {info->size[0], info->size[1], 1}};
    check(x3pio_read(reader, X3PIO_VIEW, &layer, &into),
          x3pio_reader_message(reader));
}

cv::Mat read_z(x3pio_reader *reader)
{
    const x3pio_info *info = x3pio_reader_info(reader);
    cv::Mat heights(static_cast<int>(info->size[1]),
                    static_cast<int>(info->size[0]), CV_32F);
    read_layer(reader, heights);
    return heights;
}

// Only the points that are measured enter the average: the blur of the heights
// is divided by the blur of the mask of these points. A point that is not
// measured stays NaN.
cv::Mat smooth(const cv::Mat &heights)
{
    cv::Mat measured;
    cv::compare(heights, heights, measured, cv::CMP_EQ);
    cv::Mat weights;
    measured.convertTo(weights, CV_32F, 1.0 / 255.0);
    cv::Mat values = heights.clone();
    values.setTo(0.0, ~measured);
    cv::GaussianBlur(values, values, cv::Size(5, 5), 1.0);
    cv::GaussianBlur(weights, weights, cv::Size(5, 5), 1.0);
    cv::Mat smoothed;
    cv::divide(values, weights, smoothed);
    smoothed.setTo(std::numeric_limits<float>::quiet_NaN(), ~measured);
    return smoothed;
}

void write_z(const char *path, const x3pio_reader *source,
             const cv::Mat &heights)
{
    const Writer writer = create_writer(path, float_surface(source));
    x3pio_const_buffers from{};
    from.z = bottom_up<x3pio_const_channel>(heights);
    check(x3pio_write(writer.get(), X3PIO_VIEW, &from, heights.total()),
          x3pio_writer_message(writer.get()));
    check(x3pio_finish(writer.get()), x3pio_writer_message(writer.get()));
}

// Into a region of a larger image.
cv::Mat read_into_region(x3pio_reader *reader)
{
    const x3pio_info *info = x3pio_reader_info(reader);
    const int columns = static_cast<int>(info->size[0]);
    const int rows = static_cast<int>(info->size[1]);
    cv::Mat canvas = cv::Mat::zeros(rows + 100, columns + 200, CV_32F);
    cv::Mat region = canvas(cv::Rect(100, 50, columns, rows));
    read_layer(reader, region);
    return canvas;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: " << argv[0] << " input.x3p output.x3p\n";
        return 1;
    }
    try
    {
        const Reader reader = open_reader(argv[1]);
        const cv::Mat smoothed = smooth(read_z(reader.get()));
        write_z(argv[2], reader.get(), smoothed);
        read_into_region(reader.get());
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
