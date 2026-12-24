// Read an x3p file into a Point Cloud Library cloud, thin it out with a voxel
// grid and write the result as a point cloud.

#include <x3pio/x3pio.h>

#include <pcl/common/common.h>
#include <pcl/filters/voxel_grid.h>
#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{

using Cloud = pcl::PointCloud<pcl::PointXYZ>;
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

// The coordinates are the members of the points of the cloud, which a PCL point
// pads to 16 bytes, so the stride along u is the size of the point and not that
// of three floats. The library reads and writes the vector of the cloud as it
// is. A stride along v of 0 means that the rows follow each other.
template <typename Channel> Channel member(decltype(Channel::data) first)
{
    Channel channel{};
    channel.data = first;
    channel.type = X3PIO_FLOAT;
    channel.stride[0] = static_cast<std::ptrdiff_t>(sizeof(pcl::PointXYZ));
    return channel;
}

// A surface or a profile is an organized cloud: the matrix of the points, whose
// size is the width and the height. A point that was not measured is NaN, as
// PCL has it. A point cloud is an unorganized cloud, which has a height of 1
// and all points in the width. Where a file stores no x and y, the library
// gives the position in the grid times the increments. Of a file with layers,
// the first one is read. A cloud is usually registered with other clouds, which
// are in the global coordinate system, so the points are read in that system.
Cloud read_cloud(const char *path)
{
    const Reader reader = open_reader(path);
    const x3pio_info *info = x3pio_reader_info(reader.get());

    Cloud cloud;
    cloud.width = static_cast<std::uint32_t>(info->size[0]);
    cloud.height = static_cast<std::uint32_t>(info->size[1]);
    cloud.points.resize(info->size[0] * info->size[1]);
    cloud.is_dense = false;

    pcl::PointXYZ *points = cloud.points.data();
    x3pio_buffers into{};
    into.x = member<x3pio_channel>(&points->x);
    into.y = member<x3pio_channel>(&points->y);
    into.z = member<x3pio_channel>(&points->z);
    const x3pio_region layer{{0, 0, 0}, {info->size[0], info->size[1], 1}};
    check(x3pio_read(reader.get(), X3PIO_GLOBAL, &layer, &into),
          x3pio_reader_message(reader.get()));
    return cloud;
}

void write_cloud(const char *path, const Cloud &cloud)
{
    // The points are in the global coordinate system and the transformation of
    // the new file is the identity, so its view system is the global one.
    const Writer writer = create_writer(
        path, x3pio_point_cloud(cloud.points.size(), X3PIO_FLOAT));
    const pcl::PointXYZ *points = cloud.points.data();
    x3pio_const_buffers from{};
    from.x = member<x3pio_const_channel>(&points->x);
    from.y = member<x3pio_const_channel>(&points->y);
    from.z = member<x3pio_const_channel>(&points->z);
    check(x3pio_write(writer.get(), X3PIO_VIEW, &from, cloud.points.size()),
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
        const Cloud cloud = read_cloud(argv[1]);
        pcl::PointXYZ lowest;
        pcl::PointXYZ highest;
        pcl::getMinMax3D(cloud, lowest, highest);
        std::cout << cloud.width << " x " << cloud.height << " points, z from "
                  << lowest.z << " m to " << highest.z << " m\n";

        // The filter drops the points that are not finite and thins the rest
        // out to one point per voxel of a thirtieth of the size of the cloud.
        const float leaf = (highest.x - lowest.x) / 30.0F;
        Cloud thinned;
        pcl::VoxelGrid<pcl::PointXYZ> grid;
        grid.setInputCloud(cloud.makeShared());
        grid.setLeafSize(leaf, leaf, leaf);
        grid.filter(thinned);
        std::cout << thinned.size() << " points remain\n";
        write_cloud(argv[2], thinned);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
