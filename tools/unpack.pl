# Usage: perl unpack.pl archive directory
use File::Path;
open(IN, $ARGV[0]) or die "open: $!"; binmode IN;
while (my $line = <IN>) {
	my ($name, $size) = $line =~ /^(\S+) (\d+)$/ or die "bad header";
	my $path = "$ARGV[1]/$name";
	(my $dir = $path) =~ s/\/[^\/]*$//;
	mkpath($dir) unless -d $dir;
	my $data = '';
	read(IN, $data, $size) == $size or die "short archive" if $size;
	open(OUT, ">$path") or die "write $path: $!"; binmode OUT;
	print OUT $data; close OUT;
}
