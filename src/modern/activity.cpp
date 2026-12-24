/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 *
 *  v7.0.0 activity & explorer utilities.
 */

#include "constants.h"
#include "extras.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QWidget>

namespace modern
{
namespace
{
int countRunningRows( const QTableWidget * table )
{
	if( !table || table->columnCount() < 2 ){

		return 0 ;
	}

	int running = 0 ;
	const int rows = table->rowCount() ;

	for( int r = 0 ; r < rows ; ++r ){

		const auto * item = table->item( r,1 ) ;

		if( item && item->data( StateRole ).toString() == QLatin1String( "Running" ) ){

			++running ;
		}
	}

	return running ;
}
}

bool revealInExplorer( const QString& path )
{
	const auto trimmed = path.trimmed() ;

	if( trimmed.isEmpty() ){

		return false ;
	}

	const QFileInfo info( trimmed ) ;

	if( !info.exists() ){

		return false ;
	}

	if( info.isDir() ){

		return QDesktopServices::openUrl( QUrl::fromLocalFile( info.absoluteFilePath() ) ) ;
	}

#ifdef Q_OS_WIN
	if( info.isFile() ){

		const auto nativePath = QDir::toNativeSeparators( info.absoluteFilePath() ) ;

		if( QProcess::startDetached( QStringLiteral( "explorer.exe" ),
					     { QStringLiteral( "/select," ) + nativePath } ) ){

			return true ;
		}
	}

	return QDesktopServices::openUrl( QUrl::fromLocalFile( info.absoluteFilePath() ) ) ;
#elif defined( Q_OS_MACOS )
	if( QProcess::startDetached( QStringLiteral( "open" ),
				     { QStringLiteral( "-R" ),info.absoluteFilePath() } ) ){

		return true ;
	}

	return QDesktopServices::openUrl( QUrl::fromLocalFile( info.absolutePath() ) ) ;
#else
	return QDesktopServices::openUrl( QUrl::fromLocalFile( info.absolutePath() ) ) ;
#endif
}

int activeDownloadCount()
{
	int count = 0 ;
	bool basicRunning = false ;

	const auto tops = QApplication::topLevelWidgets() ;

	for( QWidget * top : tops ){

		if( !top ){

			continue ;
		}

		if( const auto * directTable = qobject_cast< const QTableWidget * >( top ) ){

			count += countRunningRows( directTable ) ;
		}

		const auto tables = top->findChildren< QTableWidget * >() ;

		for( const QTableWidget * table : tables ){

			count += countRunningRows( table ) ;
		}

		if( !basicRunning ){

			const auto buttons = top->findChildren< QAbstractButton * >() ;

			for( const QAbstractButton * btn : buttons ){

				if( btn && ( btn->property( prop::listOnly ).isValid() || btn->objectName() == QLatin1String( "pbCancel" ) ) &&
				    isBasicDownloadRunning( btn ) ){

					basicRunning = true ;
					++count ;
					break ;
				}
			}
		}
	}

	return count ;
}
}
