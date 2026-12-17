/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_MOTION_H
#define MODERN_MOTION_H

#include <QColor>
#include <QElapsedTimer>
#include <QFrame>
#include <QTabWidget>
#include <QTimer>
#include <QEasingCurve>
#include <QPointer>
#include <QWidget>

#include <functional>

class QApplication ;

namespace modern
{
	// How long things move, in milliseconds. Short enough to never be waited for.
	constexpr int quick = 120 ;
	constexpr int steady = 190 ;

	// Settings > Look > Smooth animations
	bool motionEnabled() ;
	void setMotion( bool enabled,std::function< void( bool ) > save ) ;
	void toggleMotion( bool enabled ) ; // remembers it

	QColor blend( const QColor& from,const QColor& to,qreal amount ) ;

	// A number that glides to its new value and calls "changed" on the way.
	// A slow frame makes it take longer, it never skips to the end.
	class Ease : public QObject
	{
	public:
		Ease( QObject * parent,int duration,std::function< void() > changed ) ;
		~Ease() override ;
		void to( qreal target ) ; // glides
		void set( qreal value,bool tell = true ) ; // jumps
		void stop() ;
		void setCurve( const QEasingCurve& ) ;
		void whenDone( std::function< void() > ) ; // not called by set() and stop()
		bool step( qreal milliseconds ) ; // false when the target is reached
		bool running() const
		{
			return m_running ;
		}
		qreal value() const
		{
			return m_value ;
		}
		qreal target() const
		{
			return m_target ;
		}
	private:
		std::function< void() > m_changed ;
		std::function< void() > m_done ;
		QEasingCurve m_curve = QEasingCurve::OutCubic ;
		qreal m_duration ;
		qreal m_elapsed = 0 ;
		qreal m_from = 0 ;
		qreal m_value = 0 ;
		qreal m_target = 0 ;
		bool m_running = false ;
	} ;

	// Milliseconds between two frames of the screen
	int frameInterval() ;

	// Buttons, switches, inputs, popups and scrolling of the whole app
	void installMotion( QApplication& ) ;

	// Fades a widget in while it rises to its place
	void reveal( QWidget *,int distance = 10,int duration = steady ) ;

	// Reveals a page every time it becomes the current one
	void revealPages( QTabWidget * ) ;

	// Opens and closes its content vertically
	class Collapsible : public QWidget
	{
	public:
		Collapsible( QWidget * content,int topMargin,QWidget * parent ) ;
		void setOpen( bool ) ;
		bool isOpen() const
		{
			return m_open && m_open->target() > 0 ;
		}
		QSize sizeHint() const override ;
		QSize minimumSizeHint() const override ;
		bool eventFilter( QObject *,QEvent * ) override ;
	protected:
		void resizeEvent( QResizeEvent * ) override ;
	private:
		int contentHeight() const ;
		QWidget * m_content ;
		int m_margin ;
		Ease * m_open ;
	} ;

	// Rounded progress bar with a smooth value and a moving highlight while there is none
	class Progress : public QWidget
	{
	public:
		Progress( QWidget * parent ) ;
		void setValue( double percent ) ; // below zero: working, no numbers yet
		double value() const
		{
			return m_busy ? -1.0 : m_value->target() ;
		}
		QSize sizeHint() const override ;
	protected:
		void paintEvent( QPaintEvent * ) override ;
		void hideEvent( QHideEvent * ) override ;
		void showEvent( QShowEvent * ) override ;
	private:
		void updateSweep() ;
		Ease * m_value ;
		QTimer * m_timer ;
		QElapsedTimer m_clock ;
		qreal m_sweep = 0 ;
		bool m_busy = true ;
	} ;

	void paintProgress( QPainter&,const QRectF&,qreal percent,qreal sweep,bool leftToRight ) ;
}

#endif
