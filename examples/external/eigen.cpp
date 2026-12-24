// Remove the best-fit plane of an x3p file with Eigen.

#include <x3pio/x3pio.h>

#include <Eigen/Dense>

#include <cmath>
#include <iostream>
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

// Eigen stores a matrix column by column: the numbers along u are one column
// apart, and those along v are one element apart. The matrix is double,
// whatever the data type of the file, and the library converts the heights.
template <typename Channel>
Channel channel_of(decltype(Channel::data) data, Eigen::Index rows)
{
    Channel channel{};
    channel.data = data;
    channel.type = X3PIO_DOUBLE;
    channel.stride[0] = static_cast<std::ptrdiff_t>(rows * sizeof(double));
    channel.stride[1] = static_cast<std::ptrdiff_t>(sizeof(double));
    return channel;
}

// The z coordinates of the first layer as a matrix of rows along v.
Eigen::MatrixXd read_matrix(x3pio_reader *reader)
{
    const x3pio_info *info = x3pio_reader_info(reader);
    if (!info->axes[0].incremental || !info->axes[1].incremental)
    {
        throw std::runtime_error("the file has no z matrix");
    }
    Eigen::MatrixXd heights(static_cast<Eigen::Index>(info->size[1]),
                            static_cast<Eigen::Index>(info->size[0]));
    x3pio_buffers into{};
    into.z = channel_of<x3pio_channel>(heights.data(), heights.rows());
    const x3pio_region layer{{0, 0, 0}, {info->size[0], info->size[1], 1}};
    check(x3pio_read(reader, X3PIO_VIEW, &layer, &into),
          x3pio_reader_message(reader));
    return heights;
}

// z = offset + slope_x * x + slope_y * y, with x and y counted in points
struct Plane
{
    double offset;
    double slope_x;
    double slope_y;
};

Plane fit_plane(const Eigen::MatrixXd &heights)
{
    // A point that is not measured is NaN and is left out.
    const Eigen::Index count = (heights.array() == heights.array()).count();
    Eigen::MatrixXd design(count, 3);
    Eigen::VectorXd z(count);
    Eigen::Index row = 0;
    const Eigen::Index columns = heights.cols();
    const Eigen::Index rows = heights.rows();
    for (Eigen::Index x = 0; x < columns; ++x)
    {
        const double point_x = static_cast<double>(x);
        for (Eigen::Index y = 0; y < rows; ++y)
        {
            if (!std::isnan(heights(y, x)))
            {
                design.row(row) << 1.0, point_x, static_cast<double>(y);
                z(row++) = heights(y, x);
            }
        }
    }
    const Eigen::Vector3d solution = design.colPivHouseholderQr().solve(z);
    return {solution(0), solution(1), solution(2)};
}

void remove_plane(Eigen::MatrixXd &heights, const Plane &plane)
{
    const Eigen::Index columns = heights.cols();
    const Eigen::Index rows = heights.rows();
    for (Eigen::Index x = 0; x < columns; ++x)
    {
        const double column_offset =
            plane.offset + plane.slope_x * static_cast<double>(x);
        for (Eigen::Index y = 0; y < rows; ++y)
        {
            heights(y, x) -=
                column_offset + plane.slope_y * static_cast<double>(y);
        }
    }
}

void write_matrix(const char *path, const x3pio_reader *source,
                  const Eigen::MatrixXd &heights)
{
    const Writer writer = create_writer(path, float_surface(source));
    x3pio_const_buffers from{};
    from.z = channel_of<x3pio_const_channel>(heights.data(), heights.rows());
    check(x3pio_write(writer.get(), X3PIO_VIEW, &from,
                      static_cast<std::size_t>(heights.size())),
          x3pio_writer_message(writer.get()));
    check(x3pio_finish(writer.get()), x3pio_writer_message(writer.get()));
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
        Eigen::MatrixXd heights = read_matrix(reader.get());
        remove_plane(heights, fit_plane(heights));
        write_matrix(argv[2], reader.get(), heights);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
