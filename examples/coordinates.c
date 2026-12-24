#include <x3pio/file.h>
#include <x3pio/x3pio.h>

#include <stdio.h>
#include <stdlib.h>

/* How a measurement program handles coordinate systems. A file holds a
 * measurement in the view system, that of the sensor, and its transformation is
 * the pose of the view in the global system, here the system of a part. The
 * program evaluates a surface in the view system and uses the pose only to say
 * where something is on the part. Points that it has in the part system, as a
 * coordinate measuring machine delivers them, go in and come out as they are.
 */

enum
{
    WIDTH = 64,
    HEIGHT = 48,
    /* The region that is cut out. */
    U0 = 16,
    V0 = 8,
    CUT_WIDTH = 32,
    CUT_HEIGHT = 24
};

#define STEP 2e-6

/* The pose of the sensor when it measures: turned by 90 degrees about z and
 * moved to the place of the patch on the part. A program knows it before the
 * measurement, from its machine or robot and the alignment of the part. */
static x3pio_transformation sensor_pose(void)
{
    const double z_axis[3] = {0.0, 0.0, 1.0};
    x3pio_transformation pose;
    x3pio_transformation_from_axis_angle(z_axis, 90.0, X3PIO_ANGLE_DEGREES,
                                         &pose);
    pose.offset[0] = 0.250;
    pose.offset[1] = -0.120;
    pose.offset[2] = 0.005;
    return pose;
}

/* Writes a z matrix in the view system with the pose of the view. The numbers
 * are those of the sensor; the pose is stored beside them, not applied. */
static x3pio_status save(const char *path, size_t width, size_t height,
                         const x3pio_transformation *pose, const double *z,
                         size_t row_stride)
{
    x3pio_document *document = NULL;
    x3pio_document_create(&document);
    x3pio_document_set_feature_surface(document, width, height, STEP, STEP,
                                       X3PIO_TYPE_DOUBLE, 1.0, 1);
    x3pio_document_set_transformation(document, pose);
    x3pio_document_set_software_metadata(document, "coordinates", "1.0");
    x3pio_writer *writer = NULL;
    x3pio_writer_create(&writer);
    x3pio_status status = x3pio_create_file(writer, path, document);
    if (status == X3PIO_OK)
    {
        x3pio_layout layout = *x3pio_layout_packed(X3PIO_TYPE_DOUBLE);
        layout.row_stride = (ptrdiff_t)(row_stride * sizeof *z);
        status = x3pio_write_z_matrix(writer, &layout, z);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_end_file(writer);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_writer_error_message(writer));
    }
    x3pio_writer_free(writer);
    x3pio_document_free(document);
    return status;
}

/* Where the point (u, v) of a matrix with the height z lies on the part. */
static void print_on_part(const char *name, const x3pio_transformation *pose,
                          size_t u, size_t v, double z)
{
    const double view[3] = {(double)u * STEP, (double)v * STEP, z};
    double part[3];
    x3pio_transformation_to_global(pose, view, part);
    printf("%-28s (%.6f, %.6f, %.6f) m\n", name, part[0], part[1], part[2]);
}

/* Points probed on the part, in part coordinates. The offset moves to their
 * centre, the file holds view coordinates around it, and the program reads part
 * coordinates again. */
static x3pio_status probed_points(const char *path)
{
    enum
    {
        POINTS = 4
    };
    static const double part[POINTS][3] = {{0.250, -0.120, 0.005},
                                           {0.262, -0.120, 0.005},
                                           {0.262, -0.108, 0.006},
                                           {0.250, -0.108, 0.006}};
    x3pio_const_fields from;
    x3pio_const_fields_init(&from);
    x3pio_const_fields_interleaved(&from, X3PIO_TYPE_DOUBLE, part);
    x3pio_transformation pose = x3pio_transformation_identity();
    x3pio_transformation_center(&pose, &from, POINTS);

    x3pio_document *document = NULL;
    x3pio_document_create(&document);
    x3pio_document_set_feature_point_cloud(document, POINTS, X3PIO_TYPE_DOUBLE,
                                           1.0);
    x3pio_document_set_transformation(document, &pose);
    x3pio_document_set_software_metadata(document, "coordinates", "1.0");
    x3pio_writer *writer = NULL;
    x3pio_writer_create(&writer);
    x3pio_status status = x3pio_create_file(writer, path, document);
    if (status == X3PIO_OK)
    {
        status = x3pio_write_global_points(writer, &from, POINTS);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_end_file(writer);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_writer_error_message(writer));
    }
    x3pio_writer_free(writer);
    x3pio_document_free(document);
    if (status != X3PIO_OK)
    {
        return status;
    }

    double back[POINTS][3];
    x3pio_fields into;
    x3pio_fields_init(&into);
    x3pio_fields_interleaved(&into, X3PIO_TYPE_DOUBLE, back);
    x3pio_reader *reader = NULL;
    x3pio_reader_create(&reader);
    status = x3pio_open_file(reader, path);
    if (status == X3PIO_OK)
    {
        status = x3pio_read_global_points(reader, &into, POINTS);
    }
    if (status == X3PIO_OK)
    {
        printf("%-28s (%.6f, %.6f, %.6f) m\n",
               "third probed point:", back[2][0], back[2][1], back[2][2]);
    }
    else
    {
        fprintf(stderr, "%s\n", x3pio_reader_error_message(reader));
    }
    x3pio_reader_free(reader);
    return status;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "coordinates.x3p";
    const char *cut_path = argc > 2 ? argv[2] : "coordinates_cut.x3p";
    const char *probed_path = argc > 3 ? argv[3] : "coordinates_probed.x3p";
    static double z[WIDTH * HEIGHT];
    for (size_t v = 0; v < HEIGHT; ++v)
    {
        for (size_t u = 0; u < WIDTH; ++u)
        {
            z[v * WIDTH + u] = 1e-7 * (double)(u % 8) + 1e-8 * (double)v;
        }
    }
    const x3pio_transformation pose = sensor_pose();
    if (save(path, WIDTH, HEIGHT, &pose, z, WIDTH) != X3PIO_OK)
    {
        return EXIT_FAILURE;
    }

    /* Loading: the matrix for the evaluation and the pose beside it. */
    x3pio_reader *reader = NULL;
    x3pio_reader_create(&reader);
    x3pio_status status = x3pio_open_file(reader, path);
    static double loaded[WIDTH * HEIGHT];
    x3pio_transformation loaded_pose = x3pio_transformation_identity();
    if (status == X3PIO_OK)
    {
        const x3pio_document *document = x3pio_reader_document(reader);
        const x3pio_dimensions size = x3pio_document_dimensions(document);
        /* A file without a z matrix, such as a point cloud, takes the path of
         * the points instead: x3pio_read_points(). */
        if (!x3pio_document_has_z_matrix(document) || size.size_x != WIDTH
            || size.size_y != HEIGHT || size.size_z != 1)
        {
            status = X3PIO_ERR_UNSUPPORTED;
        }
        else
        {
            loaded_pose = x3pio_document_transformation(document);
            status = x3pio_read_z_matrix(
                reader, x3pio_layout_packed(X3PIO_TYPE_DOUBLE), loaded);
        }
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_reader_error_message(reader));
    }
    x3pio_reader_free(reader);
    if (status != X3PIO_OK)
    {
        return EXIT_FAILURE;
    }

    /* Evaluating: in the view system, where the surface is a function of x and
     * y. No transformation takes part. */
    double sum = 0.0;
    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT; ++i)
    {
        sum += loaded[i];
    }
    printf("mean z in the view system    %g m\n",
           sum / (double)((size_t)WIDTH * HEIGHT));

    /* Placing: only now does the pose act. */
    print_on_part("point (16, 8) on the part:", &loaded_pose, U0, V0,
                  loaded[V0 * WIDTH + U0]);

    /* Cutting a region: its first point becomes the origin of its view, so its
     * pose is the old one after a shift by the position of that point. */
    x3pio_transformation shift = x3pio_transformation_identity();
    shift.offset[0] = (double)U0 * STEP;
    shift.offset[1] = (double)V0 * STEP;
    x3pio_transformation cut_pose;
    x3pio_transformation_compose(&loaded_pose, &shift, &cut_pose);
    status = save(cut_path, CUT_WIDTH, CUT_HEIGHT, &cut_pose,
                  &loaded[V0 * WIDTH + U0], WIDTH);
    if (status == X3PIO_OK)
    {
        print_on_part("point (0, 0) of the region:", &cut_pose, 0, 0,
                      loaded[V0 * WIDTH + U0]);
    }
    if (status == X3PIO_OK)
    {
        status = probed_points(probed_path);
    }
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
